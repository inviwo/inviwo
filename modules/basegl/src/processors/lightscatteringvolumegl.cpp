/*********************************************************************************
 *
 * Inviwo - Interactive Visualization Workshop
 *
 * Copyright (c) 2026 Inviwo Foundation
 * All rights reserved.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions are met:
 *
 * 1. Redistributions of source code must retain the above copyright notice, this
 * list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright notice,
 * this list of conditions and the following disclaimer in the documentation
 * and/or other materials provided with the distribution.
 *
 * THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS" AND
 * ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED
 * WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
 * DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT OWNER OR CONTRIBUTORS BE LIABLE FOR
 * ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES
 * (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES;
 * LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND
 * ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
 * (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS
 * SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
 *
 *********************************************************************************/

#include <modules/basegl/processors/lightscatteringvolumegl.h>

#include <inviwo/core/algorithm/boundingbox.h>
#include <inviwo/core/algorithm/markdown.h>
#include <inviwo/core/datastructures/camera/orthographiccamera.h>
#include <inviwo/core/datastructures/coordinatetransformer.h>
#include <inviwo/core/datastructures/light/lightsource.h>
#include <inviwo/core/datastructures/transferfunction.h>
#include <inviwo/core/datastructures/volume/volume.h>
#include <inviwo/core/processors/processorinfo.h>
#include <inviwo/core/processors/processorstate.h>
#include <inviwo/core/processors/processortags.h>
#include <inviwo/core/properties/constraintbehavior.h>
#include <inviwo/core/properties/invalidationlevel.h>
#include <inviwo/core/util/formats.h>
#include <inviwo/core/util/glmvec.h>
#include <inviwo/core/util/glmmat.h>
#include <modules/opengl/geometry/meshgl.h>
#include <modules/opengl/glformats.h>
#include <modules/opengl/inviwoopengl.h>
#include <modules/opengl/openglutils.h>
#include <modules/opengl/shader/shaderobject.h>
#include <modules/opengl/sharedopenglresources.h>
#include <modules/opengl/texture/textureunit.h>
#include <modules/opengl/texture/textureutils.h>
#include <modules/opengl/volume/volumegl.h>
#include <modules/opengl/volume/volumeutils.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <initializer_list>
#include <numbers>
#include <string>

#include <glbinding/Binding.h>
#include <glm/common.hpp>
#include <glm/geometric.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <glm/matrix.hpp>
#include <glm/trigonometric.hpp>

namespace inviwo {

namespace {

constexpr std::array<vec3, 6> faceNormals{vec3{1.0f, 0.0f, 0.0f}, vec3{-1.0f, 0.0f, 0.0f},
                                          vec3{0.0f, 1.0f, 0.0f}, vec3{0.0f, -1.0f, 0.0f},
                                          vec3{0.0f, 0.0f, 1.0f}, vec3{0.0f, 0.0f, -1.0f}};

constexpr vec3 volumeCenter{0.5f};
// Below this weight the secondary propagation pass is skipped
constexpr float blendThreshold = 0.999f;

struct Axes {
    int primaryFace;
    int secondaryFace;
    float blendingFactor;
};

// Selects the two cube faces with the largest projection along the direction of travel. The
// propagation starts at the opposite face and runs towards the selected face. The blending
// factor is the weight of the primary face, after Ropinski et al. 2010, Sec. 4.2. The weights
// 1 - 2 * angle / pi of both faces are normalized to sum to 1, which also makes the weights 0.5
// when the primary face changes.
Axes selectAxes(const vec3& travel) {
    float best = -2.0f;
    float second = -2.0f;
    int bestFace = 0;
    int secondFace = 1;
    for (int i = 0; i < static_cast<int>(faceNormals.size()); ++i) {
        const float val = glm::dot(faceNormals[i], travel);
        if (val > best) {
            second = best;
            secondFace = bestFace;
            best = val;
            bestFace = i;
        } else if (val > second) {
            second = val;
            secondFace = i;
        }
    }
    const auto weight = [](float cosAngle) {
        return 1.0f -
               2.0f * std::acos(std::clamp(cosAngle, -1.0f, 1.0f)) / std::numbers::pi_v<float>;
    };
    const float w0 = std::max(weight(best), 0.0f);
    const float w1 = std::max(weight(second), 0.0f);
    return {.primaryFace = bestFace,
            .secondaryFace = secondFace,
            .blendingFactor = w0 + w1 > 0.0f ? w0 / (w0 + w1) : 1.0f};
}

// Maps permuted texture coordinates, where slices are propagated along +z starting at the face
// opposite to the given exit face, to volume texture coordinates.
mat4 permutationMatrix(int exitFace) {
    const int axis = exitFace / 2;
    const float sign = faceNormals[exitFace][axis];
    const int u = axis == 0 ? 1 : 0;
    const int v = axis == 2 ? 1 : 2;

    mat4 m{0.0f};
    m[0][u] = 1.0f;
    m[1][v] = 1.0f;
    m[2][axis] = sign;
    m[3][axis] = sign < 0.0f ? 1.0f : 0.0f;
    m[3][3] = 1.0f;
    return m;
}

size3_t permutedDimensions(int exitFace, const size3_t& dims) {
    const int axis = exitFace / 2;
    const int u = axis == 0 ? 1 : 0;
    const int v = axis == 2 ? 1 : 2;
    return {dims[u], dims[v], dims[axis]};
}

vec3 normalizeOrDefault(const vec3& dir, const vec3& fallback) {
    const float len = glm::length(dir);
    return len > 0.0f ? dir / len : fallback;
}

void setBorderColor(const Texture3D& tex, const vec4& color) {
    tex.bind();
    glTexParameterfv(GL_TEXTURE_3D, GL_TEXTURE_BORDER_COLOR, glm::value_ptr(color));
    tex.unbind();
}

// Each slice samples the previously rendered slice of the texture that is attached to the FBO.
// glTextureBarrier (GL 4.5 / ARB_texture_barrier) makes those writes visible to subsequent
// texture fetches. It is not available on all platforms (e.g. macOS), fall back to glFlush there.
void sliceBarrier(bool hasTextureBarrier) {
    if (hasTextureBarrier) {
        glTextureBarrier();
    } else {
        glFlush();
    }
}

}  // namespace

const ProcessorInfo LightScatteringVolumeGL::processorInfo_{
    "org.inviwo.LightScatteringVolumeGL",  // Class identifier
    "Light Scattering Volume",             // Display name
    "Illumination",                        // Category
    CodeState::Experimental,               // Code state
    Tags::GL,                              // Tags
    R"(Computes a light volume with volumetric scattering and shadowing using slice-based light
    propagation, after Ropinski, Döring, Rezk-Salama: *Interactive Volumetric Lighting Simulating
    Scattering and Shadowing*, IEEE Pacific Visualization 2010.

    Light is propagated slice by slice through the volume starting at the face closest to the light
    source. For each voxel the chromaticity of the in-scattered light (RGB) is composited from the
    transfer function color and the chromaticity on the previous slice, blurred within a cone
    around the light direction using a Phong lobe phase function. The luminance (A) is attenuated
    with a single lookup to retain hard shadow borders. To avoid popping when the light moves, the
    propagation is performed along the two volume axes closest to the light direction and the
    results are blended. An optional second pass propagates the result towards the camera to
    simulate scattering towards the eye, which brightens otherwise pitch-black shadows.

    The output is an RGBA volume where A holds the attenuated luminance and RGB holds, depending
    on the output mode, the chromaticity modulated by the luminance (default), the chromaticity, or
    the luminance. The light volume can be used by the Light Volume Raycaster or the Lighting
    Raycaster. Note that the chromaticity picks up the transfer function color, which the
    raycaster multiplies with the transfer function color again (t(x) * c(x) in the paper). The
    light color is normalized to a maximum component of 1, use the intensity scaling of the
    raycaster to adjust the brightness.

    Compared to the Light Volume processor this processor adds the scattering term, the cone blur,
    the view pass, and handles point lights located inside the volume.
    )"_unindentHelp,
};
const ProcessorInfo& LightScatteringVolumeGL::getProcessorInfo() const { return processorInfo_; }

LightScatteringVolumeGL::Pass::Pass()
    : fbo{}, tex{createTexture(size3_t{1}, DataVec4UInt8::id(), vec4{1.0f})} {}

Texture3D LightScatteringVolumeGL::createTexture(size3_t dims, DataFormatId format,
                                                 const vec4& borderColor) {
    Texture3D tex{
        dims, GLFormats::get(format), GL_LINEAR, swizzlemasks::rgba,
        std::array<GLenum, 3>{GL_CLAMP_TO_BORDER, GL_CLAMP_TO_BORDER, GL_CLAMP_TO_BORDER}};
    setBorderColor(tex, borderColor);
    tex.initialize(nullptr);
    return tex;
}

LightScatteringVolumeGL::LightScatteringVolumeGL()
    : Processor{}
    , inport_{"inport", "Input scalar volume"_help}
    , outport_{"outport",
               "Light volume, rgb = scattered light chromaticity, a = attenuated luminance"_help}
    , lightSource_{"lightSource",
                   "Light source, directional lights use the light direction, all other types are "
                   "treated as point lights at the light position"_help}
    , transferFunction_{"transferFunction", "Transfer Function",
                        "Determines the color and opacity used for scattering and absorption"_help,
                        TransferFunction{
                            {{.pos = 0.0, .color = vec4{0.0f}}, {.pos = 1.0, .color = vec4{1.0f}}}},
                        &inport_}
    , coneAngle_{"coneAngle",
                 "Cone Angle",
                 "Maximum half angle (degrees) of the cone in which the chromaticity is "
                 "scattered. The angle is reduced with increasing opacity, 0 disables the "
                 "scattering blur."_help,
                 45.0f,
                 {0.0f, ConstraintBehavior::Immutable},
                 {60.0f, ConstraintBehavior::Immutable},
                 1.0f}
    , phaseExponent_{"phaseExponent",
                     "Phase Exponent",
                     "Fall-off exponent of the Phong lobe phase function. Higher values give a "
                     "more forward peaked scattering."_help,
                     2.0f,
                     {0.0f, ConstraintBehavior::Immutable},
                     {32.0f, ConstraintBehavior::Ignore},
                     0.1f}
    , blendAxes_{"blendAxes", "Blend Propagation Axes",
                 "Propagate along the two closest volume axes and blend the results to avoid "
                 "popping when the main axis changes. Doubles the cost of the propagation."_help,
                 true}
    , viewScattering_{"viewScattering", "Scattering Towards the Eye",
                      "Second propagation pass towards the camera. The chromaticity is scattered "
                      "along the view direction and the luminance of shadowed regions is "
                      "brightened by light arriving from behind."_help,
                      false, InvalidationLevel::InvalidOutput}
    , camera_{"camera", "Camera", util::boundingBox(inport_)}
    , viewStrength_{"viewStrength",
                    "Strength",
                    "Blends between the incident light (0) and the result of the view pass (1)"_help,
                    0.5f,
                    {0.0f, ConstraintBehavior::Immutable},
                    {1.0f, ConstraintBehavior::Immutable},
                    0.01f}
    , outputMode_{"outputMode",
                  "Output",
                  "Content of the RGB channels of the light volume. The alpha channel always "
                  "holds the luminance."_help,
                  {{"illumination", "Chromaticity × Luminance", OutputMode::Illumination},
                   {"chromaticity", "Chromaticity", OutputMode::Chromaticity},
                   {"luminance", "Luminance", OutputMode::Luminance}},
                  0}
    , volumeSize_{"volumeSize",
                  "Light Volume Size",
                  "Resolution of the light volume relative to the input volume"_help,
                  {{"1", "Full of incoming volume", 1},
                   {"1/2", "Half of incoming volume", 2},
                   {"1/4", "Quarter of incoming volume", 4}},
                  0}
    , floatPrecision_{"floatPrecision", "Float Precision",
                      "Use 32-bit float instead of 8-bit storage for the light volume"_help, false}
    , lightShader_{"lighting/lightpropagation.vert", "lighting/lightpropagation.geom",
                   "lighting/scatteringpropagation.frag", Shader::Build::No}
    , viewShader_{"lighting/lightpropagation.vert", "lighting/lightpropagation.geom",
                  "lighting/scatteringpropagation.frag", Shader::Build::No}
    , blendShader_{"lighting/lightvolumeblend.vert", "lighting/scatteringblend.geom",
                   "lighting/scatteringblend.frag", Shader::Build::No}
    , incidentTex_{createTexture(size3_t{1}, DataVec4UInt8::id(), vec4{1.0f})} {

    addPorts(inport_, outport_, lightSource_);
    viewScattering_.addProperties(camera_, viewStrength_);
    addProperties(transferFunction_, coneAngle_, phaseExponent_, blendAxes_, viewScattering_,
                  outputMode_, volumeSize_, floatPrecision_);

    for (Property* prop : std::initializer_list<Property*>{&transferFunction_, &coneAngle_,
                                                           &phaseExponent_, &blendAxes_}) {
        prop->onChange([this]() { lightInvalid_ = true; });
    }
    volumeSize_.onChange([this]() { volumeInvalid_ = true; });
    floatPrecision_.onChange([this]() { volumeInvalid_ = true; });

    for (auto* shader : {&lightShader_, &viewShader_, &blendShader_}) {
        shader->onReload([this]() { invalidate(InvalidationLevel::InvalidResources); });
    }
}

void LightScatteringVolumeGL::initializeResources() {
    viewShader_.getFragmentShaderObject()->addShaderDefine("VIEW_PASS");
    // The propagation shaders are built in updateDefines() since the remaining defines depend
    // on the light and camera type.
    blendShader_.build();
    lightInvalid_ = true;
}

int LightScatteringVolumeGL::kernelRadius() const {
    // neighbors on the previous slice that can lie within the cone, the slice distance is 1 voxel
    const float radius = std::tan(glm::radians(coneAngle_.get()));
    return std::max(1, static_cast<int>(std::ceil(radius - 1e-3f)));
}

void LightScatteringVolumeGL::updateDefines(Shader& shader, bool pointSource) const {
    auto* frag = shader.getFragmentShaderObject();
    const std::string radius = std::to_string(kernelRadius());

    bool changed = !shader.isReady();
    if (frag->hasShaderDefine("POINT_SOURCE") != pointSource) {
        frag->setShaderDefine("POINT_SOURCE", pointSource);
        changed = true;
    }
    const auto& defines = frag->getShaderDefines();
    if (auto it = defines.find("KERNEL_RADIUS"); it == defines.end() || it->second != radius) {
        frag->addShaderDefine("KERNEL_RADIUS", radius);
        changed = true;
    }
    if (changed) shader.build();
}

size3_t LightScatteringVolumeGL::outputDimensions() const {
    return inport_.getData()->getDimensions() /
           size3_t{static_cast<std::size_t>(volumeSize_.get())};
}

DataFormatId LightScatteringVolumeGL::lightVolumeFormat() const {
    return floatPrecision_ ? DataVec4Float32::id() : DataVec4UInt8::id();
}

void LightScatteringVolumeGL::updateVolume() {
    const auto dims = outputDimensions();
    if (!volumeInvalid_ && dims == dims_) return;

    dims_ = dims;
    volumeInvalid_ = false;
    lightInvalid_ = true;

    const auto format = lightVolumeFormat();
    const auto recreate = [&](Texture3D& tex, size3_t texDims) {
        if (tex.getDataFormat()->getId() != format) {
            tex = createTexture(texDims, format, vec4{1.0f});
        } else {
            tex.uploadAndResize(nullptr, texDims);
        }
    };

    recreate(incidentTex_, dims_);
    // the pass textures are resized in setupPropagation
    for (auto& pass : lightProp_.passes) recreate(pass.tex, size3_t{1});
    releaseViewPasses();

    outport_.setData(nullptr);
    auto volumeGL = std::make_shared<VolumeGL>(dims_, DataFormatBase::get(format));
    volumeGL->getTexture()->initialize(nullptr);
    volume_ = std::make_shared<Volume>(volumeGL);
    outport_.setData(volume_);
}

void LightScatteringVolumeGL::releaseViewPasses() {
    for (auto& pass : viewProp_.passes) {
        pass.tex.uploadAndResize(nullptr, size3_t{1});
        pass.dims = size3_t{1};
    }
    viewPassesAllocated_ = false;
}

auto LightScatteringVolumeGL::lightSource() const -> Source {
    const auto& light = *lightSource_.getData();
    const auto& trafo = inport_.getData()->getCoordinateTransformer();

    // The light volume holds the chromaticity of the light, the intensity is applied when
    // rendering. Normalize the color but keep dim lights.
    const vec3 color{light.intensity};
    const float maxComponent = std::max({color.r, color.g, color.b, 1.0f});
    Source src{.color = vec4{color / maxComponent, 1.0f}};
    if (light.type() == LightSourceType::Directional) {
        src.point = false;
        // Transform as a vector (w = 0), light travels along the light direction
        src.direction = normalizeOrDefault(
            vec3{trafo.transformPositionHomogeneous(dvec4{light.direction(), 0.0},
                                                    CoordinateSpace::World, CoordinateSpace::Data)},
            vec3{0.0f, 0.0f, 1.0f});
    } else {
        src.point = true;
        src.position = vec3{trafo.transformPosition(light.position(), CoordinateSpace::World,
                                                    CoordinateSpace::Data)};
    }
    return src;
}

auto LightScatteringVolumeGL::viewSource() const -> Source {
    const auto& trafo = inport_.getData()->getCoordinateTransformer();

    Source src{};
    if (dynamic_cast<const OrthographicCamera*>(&camera_.get())) {
        src.point = false;
        // light travels towards the eye
        src.direction =
            normalizeOrDefault(vec3{trafo.transformPositionHomogeneous(
                                   dvec4{camera_.getLookFrom() - camera_.getLookTo(), 0.0},
                                   CoordinateSpace::World, CoordinateSpace::Data)},
                               vec3{0.0f, 0.0f, 1.0f});
    } else {
        src.point = true;
        src.position = vec3{trafo.transformPosition(camera_.getLookFrom(), CoordinateSpace::World,
                                                    CoordinateSpace::Data)};
    }
    return src;
}

void LightScatteringVolumeGL::setupPropagation(Propagation& prop, const Source& source,
                                               bool towardsSource) {
    const vec3 travel = [&]() {
        if (!source.point) return source.direction;
        const vec3 dir =
            towardsSource ? source.position - volumeCenter : volumeCenter - source.position;
        return normalizeOrDefault(dir, vec3{0.0f, 0.0f, 1.0f});
    }();

    const auto axes = selectAxes(travel);
    prop.blendingFactor = blendAxes_ ? axes.blendingFactor : 1.0f;

    const auto setup = [&](Pass& pass, int face) {
        pass.permutation = permutationMatrix(face);
        pass.inversePermutation = glm::inverse(pass.permutation);
        pass.dims = permutedDimensions(face, dims_);
        pass.tex.uploadAndResize(nullptr, pass.dims);

        pass.sourcePosition = vec3{pass.inversePermutation * vec4{source.position, 1.0f}};
        // A source inside the volume is projected onto the face where the propagation starts
        // (light) or ends (camera), see Ropinski et al. 2010, Sec. 4.1.
        pass.sourcePosition.z = towardsSource ? std::max(pass.sourcePosition.z, 1.0f)
                                              : std::min(pass.sourcePosition.z, 0.0f);
        pass.direction = normalizeOrDefault(mat3{pass.inversePermutation} * source.direction,
                                            vec3{0.0f, 0.0f, 1.0f});
    };

    setup(prop.passes[0], axes.primaryFace);
    if (prop.blendingFactor < blendThreshold) {
        setup(prop.passes[1], axes.secondaryFace);
    }
}

void LightScatteringVolumeGL::propagate(Shader& shader, Propagation& prop, const Source& source) {
    updateDefines(shader, source.point);

    const bool viewPass = &shader == &viewShader_;
    const bool hasTextureBarrier = glbinding::Binding::TextureBarrier.isResolved();

    shader.activate();
    TextureUnitContainer units;
    utilgl::bindAndSetUniforms(shader, units, *inport_.getData(), "volume");
    {
        TextureUnit tfUnit;
        utilgl::bindTexture(transferFunction_, tfUnit);
        shader.setUniform("transferFunc", tfUnit.getUnitNumber());
        units.push_back(std::move(tfUnit));
    }
    if (viewPass) {
        TextureUnit incidentUnit;
        utilgl::bindTexture(incidentTex_, incidentUnit);
        shader.setUniform("incidentLight", incidentUnit.getUnitNumber());
        units.push_back(std::move(incidentUnit));
    }
    shader.setUniform("coneAngle", glm::radians(coneAngle_.get()));
    shader.setUniform("phaseExponent", phaseExponent_.get());

    const TextureUnit passUnit;
    shader.setUniform("lightVolume", passUnit.getUnitNumber());

    const auto* rect = SharedOpenGLResources::getPtr()->imagePlaneRect();
    const utilgl::Enable<MeshGL> enable(rect);
    const utilgl::DepthFuncState depth(GL_ALWAYS);

    const std::size_t passCount = prop.blendingFactor < blendThreshold ? 2 : 1;
    for (std::size_t i = 0; i < passCount; ++i) {
        auto& pass = prop.passes[i];

        if (!viewPass) {
            setBorderColor(pass.tex, source.color);
        }
        utilgl::bindTexture(pass.tex, passUnit);

        shader.setUniform("lightVolumeParameters.dimensions", vec3{pass.dims});
        shader.setUniform("lightVolumeParameters.reciprocalDimensions", 1.0f / vec3{pass.dims});
        shader.setUniform("permutationMatrix", pass.permutation);
        if (source.point) {
            shader.setUniform("sourcePosition", pass.sourcePosition);
        } else {
            shader.setUniform("propagationDirection", pass.direction);
        }

        const utilgl::ViewportState viewport{0, 0, static_cast<GLsizei>(pass.dims.x),
                                             static_cast<GLsizei>(pass.dims.y)};
        pass.fbo.activate();
        for (std::size_t z = 0; z < pass.dims.z; ++z) {
            pass.fbo.attachTextureLayer(&pass.tex, GL_COLOR_ATTACHMENT0, static_cast<int>(z));
            shader.setUniform("sliceNum", static_cast<int>(z));
            glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
            sliceBarrier(hasTextureBarrier);
        }
        pass.fbo.deactivate();
    }

    shader.deactivate();
}

void LightScatteringVolumeGL::blend(const Propagation& prop, Texture3D& target, OutputMode mode,
                                    float viewStrength) {
    blend(prop.passes[0].tex, prop.passes[0].inversePermutation, prop.passes[1].tex,
          prop.passes[1].inversePermutation, prop.blendingFactor, target, mode, viewStrength);
}

void LightScatteringVolumeGL::blend(const Texture3D& primary, const mat4& primaryInv,
                                    const Texture3D& secondary, const mat4& secondaryInv,
                                    float blendingFactor, Texture3D& target, OutputMode mode,
                                    float viewStrength) {
    blendShader_.activate();

    // The incident light is only sampled if viewStrength < 1, avoid binding the render target
    const Texture3D& incident = &target == &incidentTex_ ? primary : incidentTex_;

    const std::array<TextureUnit, 3> units{};
    utilgl::bindTexture(primary, units[0]);
    utilgl::bindTexture(secondary, units[1]);
    utilgl::bindTexture(incident, units[2]);
    blendShader_.setUniform("lightVolume", units[0].getUnitNumber());
    blendShader_.setUniform("lightVolumeSec", units[1].getUnitNumber());
    blendShader_.setUniform("incidentLight", units[2].getUnitNumber());

    blendShader_.setUniform("lightVolumeParameters.dimensions", vec3{dims_});
    blendShader_.setUniform("lightVolumeParameters.reciprocalDimensions", 1.0f / vec3{dims_});
    blendShader_.setUniform("permMatInv", primaryInv);
    blendShader_.setUniform("permMatInvSec", secondaryInv);
    blendShader_.setUniform("blendingFactor", blendingFactor);
    blendShader_.setUniform("viewStrength", viewStrength);
    blendShader_.setUniform("outputMode", static_cast<int>(mode));

    const utilgl::ViewportState viewport{0, 0, static_cast<GLsizei>(dims_.x),
                                         static_cast<GLsizei>(dims_.y)};
    const utilgl::DepthFuncState depth(GL_ALWAYS);
    blendFBO_.activate();
    blendFBO_.attachColorTexture(&target, 0);
    utilgl::multiDrawImagePlaneRect(static_cast<int>(dims_.z));
    blendFBO_.deactivate();

    blendShader_.deactivate();
}

void LightScatteringVolumeGL::process() {
    updateVolume();
    if (inport_.isChanged() || lightSource_.isChanged()) lightInvalid_ = true;

    volume_->setModelMatrix(inport_.getData()->getModelMatrix());
    volume_->setWorldMatrix(inport_.getData()->getWorldMatrix());
    // Request the editable representation to invalidate any other representations
    auto* outVolumeGL = volume_->getEditableRepresentation<VolumeGL>();

    if (lightInvalid_) {
        const Source light = lightSource();
        setupPropagation(lightProp_, light, false);
        propagate(lightShader_, lightProp_, light);
        blend(lightProp_, incidentTex_, OutputMode::Chromaticity, 1.0f);
        lightInvalid_ = false;
    }

    if (viewScattering_.isChecked()) {
        const Source view = viewSource();
        setupPropagation(viewProp_, view, true);
        viewPassesAllocated_ = true;
        propagate(viewShader_, viewProp_, view);
        blend(viewProp_, *outVolumeGL->getTexture(), outputMode_, viewStrength_);
    } else {
        if (viewPassesAllocated_) releaseViewPasses();
        // no view pass, copy the incident light using the identity permutation
        blend(incidentTex_, mat4{1.0f}, incidentTex_, mat4{1.0f}, 1.0f, *outVolumeGL->getTexture(),
              outputMode_, 1.0f);
    }
}

}  // namespace inviwo
