/*********************************************************************************
 *
 * Inviwo - Interactive Visualization Workshop
 *
 * Copyright (c) 2013-2026 Inviwo Foundation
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

#include <modules/basegl/processors/lightvolumegl.h>

#include <inviwo/core/algorithm/markdown.h>
#include <inviwo/core/datastructures/coordinatetransformer.h>
#include <inviwo/core/datastructures/light/lightsource.h>
#include <inviwo/core/datastructures/transferfunction.h>
#include <inviwo/core/datastructures/volume/volume.h>
#include <inviwo/core/processors/processorinfo.h>
#include <inviwo/core/processors/processorstate.h>
#include <inviwo/core/processors/processortags.h>
#include <inviwo/core/properties/invalidationlevel.h>
#include <inviwo/core/util/exception.h>
#include <inviwo/core/util/formats.h>
#include <inviwo/core/util/glmvec.h>
#include <inviwo/core/util/glmmat.h>
#include <inviwo/core/util/sourcecontext.h>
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

#include <array>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <utility>
#include <variant>

#include <glbinding/Binding.h>
#include <glm/common.hpp>
#include <glm/geometric.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <glm/matrix.hpp>
#include <glm/vector_relational.hpp>

namespace inviwo {

namespace {

constexpr std::array<int, 6> faceAxis{0, 0, 1, 1, 2, 2};

constexpr std::array<vec3, 6> faceNormals{vec3{1.0f, 0.0f, 0.0f}, vec3{-1.0f, 0.0f, 0.0f},
                                          vec3{0.0f, 1.0f, 0.0f}, vec3{0.0f, -1.0f, 0.0f},
                                          vec3{0.0f, 0.0f, 1.0f}, vec3{0.0f, 0.0f, -1.0f}};

struct PermutationMatrices {
    mat4 axis;
    mat4 light;
};

// Defines the permutation matrices for the propagation axis given by the face index.
PermutationMatrices permutationMatrices(int faceIndex) {
    const int axis = faceAxis[faceIndex];

    mat4 permMat{0.0f};
    permMat[3][3] = 1.0f;

    // Permutation of x and y
    switch (axis) {
        case 0:
            permMat[0][2] = 1.0f;
            permMat[1][1] = 1.0f;
            break;
        case 1:
            permMat[0][0] = 1.0f;
            permMat[1][2] = 1.0f;
            break;
        case 2:
            permMat[0][0] = 1.0f;
            permMat[1][1] = 1.0f;
            break;
        default: break;
    }

    mat4 permLightMat = permMat;

    // Permutation of z
    const float closestAxisZ = faceNormals[faceIndex][axis];
    permMat[2][axis] = closestAxisZ;
    permLightMat[2][axis] = glm::abs(closestAxisZ);

    // For reverse axis-aligned
    if (closestAxisZ < 0.0f) {
        permMat[3][axis] = 1.0f;
    }

    return {.axis = permMat, .light = permLightMat};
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

const ProcessorInfo LightVolumeGL::processorInfo_{
    "org.inviwo.LightVolumeGL",  // Class identifier
    "Light Volume",              // Display name
    "Illumination",              // Category
    CodeState::Experimental,     // Code state
    Tags::GL,                    // Tags
    R"(Computes a light volume for a scalar volume using slice-based light propagation.

    Light is propagated slice by slice along the two volume axes closest to the light direction.
    The two results are blended based on the angle between the light direction and the closest
    axis. The transfer function determines the absorption inside the volume. Point and
    directional light sources are supported. The resulting light volume can be used by the
    Lighting Raycaster or the Light Volume Raycaster to render volumetric shadows.

    The propagation scheme and the axis blending follow Ropinski, Döring, Rezk-Salama:
    *Interactive Volumetric Lighting Simulating Scattering and Shadowing*, IEEE Pacific
    Visualization 2010. Only the shadowing (luminance) part of the paper is implemented, the
    scattering of the chromaticity within a cone and the second pass towards the camera are not.
    Consequently, with *Support Light Color* enabled the RGB channels only hold the light color
    multiplied by the attenuation. Point lights located inside the volume are not handled. See
    the Light Scattering Volume processor for a complete implementation of the paper.
    )"_unindentHelp,
};
const ProcessorInfo& LightVolumeGL::getProcessorInfo() const { return processorInfo_; }

LightVolumeGL::PropagationParameters::PropagationParameters(const vec4& borderColor)
    : fbo{}, tex{createLightTexture(size3_t{1}, DataUInt8::id(), borderColor)} {}

Texture3D LightVolumeGL::createLightTexture(size3_t dim, DataFormatId format,
                                            const vec4& borderColor) {
    Texture3D tex{
        dim, GLFormats::get(format), GL_LINEAR, swizzlemasks::rgba,
        std::array<GLenum, 3>{GL_CLAMP_TO_BORDER, GL_CLAMP_TO_BORDER, GL_CLAMP_TO_BORDER}};
    setBorderColor(tex, borderColor);
    tex.initialize(nullptr);
    return tex;
}

LightVolumeGL::LightVolumeGL()
    : Processor{}
    , inport_{"inport", "Input scalar volume"_help}
    , outport_{"outport", "Light volume holding the incoming light intensity for each voxel"_help}
    , lightSource_{"lightSource", "Point or directional light source"_help}
    , supportColoredLight_{"supportColoredLight", "Support Light Color",
                           "Store RGBA light intensities instead of a single scalar"_help, false}
    , volumeSizeOption_{"volumeSizeOption",
                        "Light Volume Size",
                        "Resolution of the light volume relative to the input volume"_help,
                        {{"1", "Full of incoming volume", 1},
                         {"1/2", "Half of incoming volume", 2},
                         {"1/4", "Quarter of incoming volume", 4}},
                        1}
    , transferFunction_{"transferFunction", "Transfer function",
                        "Determines the absorption of light inside the volume"_help,
                        TransferFunction{
                            {{.pos = 0.0, .color = vec4{0.0f}}, {.pos = 1.0, .color = vec4{1.0f}}}},
                        &inport_}
    , floatPrecision_{"floatPrecision", "Float Precision",
                      "Use 32-bit float instead of 8-bit storage for the light volume"_help, false}
    , propagationShader_{"lighting/lightpropagation.vert", "lighting/lightpropagation.geom",
                         "lighting/lightpropagation.frag"}
    , mergeShader_{"lighting/lightvolumeblend.vert", "lighting/lightvolumeblend.geom",
                   "lighting/lightvolumeblend.frag"}
    , propParams_{PropagationParameters{borderColor()}, PropagationParameters{borderColor()}} {

    addPorts(inport_, outport_, lightSource_);
    addProperties(supportColoredLight_, volumeSizeOption_, transferFunction_, floatPrecision_);

    supportColoredLight_.onChange([this]() { supportColoredLightChanged(); });
    volumeSizeOption_.onChange([this]() { volumeSizeOptionChanged(); });
    floatPrecision_.onChange([this]() { internalVolumesInvalid_ = true; });

    propagationShader_.onReload([this]() { invalidate(InvalidationLevel::InvalidResources); });
    mergeShader_.onReload([this]() { invalidate(InvalidationLevel::InvalidResources); });

    supportColoredLightChanged();
}

void LightVolumeGL::process() {
    const bool lightColorChanged = lightSource_.isChanged() && lightSourceChanged();

    bool reattach = false;
    if (internalVolumesInvalid_ || lightColorChanged || inport_.isChanged()) {
        reattach = volumeChanged(lightColorChanged);
    }

    // Always request the editable representation, this invalidates any other representations
    auto* outVolumeGL = volume_->getEditableRepresentation<VolumeGL>();

    TextureUnitContainer units;
    const std::array<TextureUnit, 2> lightVolUnits{};
    for (std::size_t i = 0; i < propParams_.size(); ++i) {
        lightVolUnits[i].activate();
        propParams_[i].tex.bind();
    }
    TextureUnit::setZeroUnit();

    propagationShader_.activate();
    utilgl::bindAndSetUniforms(propagationShader_, units, *inport_.getData(), "volume");
    {
        TextureUnit tfUnit;
        utilgl::bindTexture(transferFunction_, tfUnit);
        propagationShader_.setUniform("transferFunc", tfUnit.getUnitNumber());
        units.push_back(std::move(tfUnit));
    }
    utilgl::setShaderUniforms(propagationShader_, *volume_, "lightVolumeParameters");

    const utilgl::ViewportState viewport{0, 0, static_cast<GLsizei>(volumeDimOut_.x),
                                         static_cast<GLsizei>(volumeDimOut_.y)};
    {
        const auto* rect = SharedOpenGLResources::getPtr()->imagePlaneRect();
        const utilgl::Enable<MeshGL> enable(rect);
        const utilgl::DepthFuncState depth(GL_ALWAYS);
        const bool hasTextureBarrier = glbinding::Binding::TextureBarrier.isResolved();

        // Perform propagation passes
        for (std::size_t i = 0; i < propParams_.size(); ++i) {
            auto& params = propParams_[i];
            params.fbo.activate();

            propagationShader_.setUniform("lightVolume", lightVolUnits[i].getUnitNumber());
            propagationShader_.setUniform("permutationMatrix", params.axisPermutation);

            if (lightType_ == LightSourceType::Point) {
                propagationShader_.setUniform("lightPos", lightPos_);
                propagationShader_.setUniform("permutedLightMatrix", params.axisPermutationLight);
            } else {
                propagationShader_.setUniform("permutedLightDirection",
                                              params.permutedLightDirection);
            }

            for (std::size_t z = 0; z < volumeDimOut_.z; ++z) {
                params.fbo.attachTextureLayer(&params.tex, GL_COLOR_ATTACHMENT0,
                                              static_cast<int>(z));
                propagationShader_.setUniform("sliceNum", static_cast<GLint>(z));
                glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
                sliceBarrier(hasTextureBarrier);
            }

            params.fbo.deactivate();
        }
    }
    propagationShader_.deactivate();

    // Perform merge pass
    mergeShader_.activate();
    mergeShader_.setUniform("lightVolume", lightVolUnits[0].getUnitNumber());
    mergeShader_.setUniform("lightVolumeSec", lightVolUnits[1].getUnitNumber());
    utilgl::setShaderUniforms(mergeShader_, *volume_, "lightVolumeParameters");
    mergeShader_.setUniform("permMatInv", propParams_[0].axisPermutationINV);
    mergeShader_.setUniform("permMatInvSec", propParams_[1].axisPermutationINV);
    mergeShader_.setUniform("blendingFactor", blendingFactor_);

    mergeFBO_.activate();
    if (reattach) {
        mergeFBO_.attachColorTexture(outVolumeGL->getTexture().get(), 0);
    }
    utilgl::multiDrawImagePlaneRect(static_cast<int>(volumeDimOut_.z));

    mergeShader_.deactivate();
    mergeFBO_.deactivate();
}

bool LightVolumeGL::lightSourceChanged() {
    const auto& lightSource = *lightSource_.getData();
    const auto& transformer = inport_.getData()->getCoordinateTransformer();

    const auto setPointLightDefine = [this](bool pointLight) {
        auto* frag = propagationShader_.getFragmentShaderObject();
        frag->setShaderDefine("POINT_LIGHT", pointLight);
        frag->build();
        propagationShader_.link();
    };

    const auto normalizeOrDefault = [](const vec3& dir) {
        return glm::length(dir) == 0.0f ? vec3{1.0f, 0.0f, 0.0f} : glm::normalize(dir);
    };

    vec3 lightDirection{0.0f};

    switch (lightSource.type()) {
        case LightSourceType::Directional: {
            if (lightType_ != LightSourceType::Directional) {
                lightType_ = LightSourceType::Directional;
                setPointLightDefine(false);
            }

            // Transform the direction as a vector (w = 0, no translation). Not a normal, so the
            // inverse transpose of transformNormal would be wrong for anisotropic volumes. Negated
            // to point from the volume towards the light, like the point light case below.
            lightDirection = normalizeOrDefault(-vec3{transformer.transformPositionHomogeneous(
                dvec4{lightSource.direction(), 0.0}, CoordinateSpace::World,
                CoordinateSpace::Data)});
            lightPos_ = lightDirection + vec3{0.5f};
            break;
        }
        case LightSourceType::Point: {
            if (lightType_ != LightSourceType::Point) {
                lightType_ = LightSourceType::Point;
                setPointLightDefine(true);
            }

            lightPos_ = vec3{transformer.transformPosition(
                lightSource.position(), CoordinateSpace::World, CoordinateSpace::Data)};
            lightDirection = normalizeOrDefault(lightPos_ - vec3{0.5f});
            break;
        }
        default:
            throw Exception(SourceContext{}, "unsupported light source '{}', expected '{}' or '{}'",
                            lightSource.type(), LightSourceType::Point,
                            LightSourceType::Directional);
    }

    updatePermutationMatrices(lightDirection);

    const vec3 color{lightSource.intensity};
    if (glm::any(glm::notEqual(color, vec3{lightColor_}))) {
        lightColor_ = vec4{color, lightColor_.a};
        return true;
    }
    return false;
}

bool LightVolumeGL::volumeChanged(bool lightColorChanged) {
    const auto outDim = outputDimensions(inport_.getData()->getDimensions());

    if (!internalVolumesInvalid_ && volumeDimOut_ == outDim) {
        if (lightColorChanged) {
            for (const auto& params : propParams_) {
                setBorderColor(params.tex, borderColor());
            }
        }
        return false;
    }

    volumeDimOut_ = outDim;
    const auto format = lightVolumeFormat();

    for (auto& params : propParams_) {
        if (params.tex.getDataFormat()->getId() != format) {
            params.tex = createLightTexture(volumeDimOut_, format, borderColor());
        } else {
            params.tex.uploadAndResize(nullptr, volumeDimOut_);
        }
    }

    outport_.setData(nullptr);
    auto volumeGL = std::make_shared<VolumeGL>(volumeDimOut_, DataFormatBase::get(format));
    volumeGL->getTexture()->initialize(nullptr);
    volume_ = std::make_shared<Volume>(volumeGL);
    outport_.setData(volume_);

    internalVolumesInvalid_ = false;
    return true;
}

void LightVolumeGL::volumeSizeOptionChanged() {
    if (inport_.hasData() &&
        outputDimensions(inport_.getData()->getDimensions()) != volumeDimOut_) {
        internalVolumesInvalid_ = true;
    }
}

void LightVolumeGL::supportColoredLightChanged() {
    auto* frag = propagationShader_.getFragmentShaderObject();
    frag->setShaderDefine("SUPPORT_LIGHT_COLOR", supportColoredLight_);
    frag->build();
    propagationShader_.link();

    if (volume_) {
        const std::size_t components = volume_->getDataFormat()->getComponents();
        if ((components < 3 && supportColoredLight_) || (components > 1 && !supportColoredLight_)) {
            internalVolumesInvalid_ = true;
        }
    }
}

void LightVolumeGL::updatePermutationMatrices(const vec3& lightDir) {
    if (lightDir_ == lightDir) return;
    lightDir_ = lightDir;

    // Find the closest and second closest axis-aligned face.
    float closestVal = glm::dot(faceNormals[0], -lightDir);
    float secondClosestVal = 0.0f;
    int closestFace = 0;
    int secondClosestFace = 0;
    for (int i = 1; i < static_cast<int>(faceNormals.size()); ++i) {
        const float val = glm::dot(faceNormals[i], -lightDir);
        if (val > closestVal) {
            secondClosestVal = closestVal;
            secondClosestFace = closestFace;
            closestVal = val;
            closestFace = i;
        } else if (val > secondClosestVal) {
            secondClosestVal = val;
            secondClosestFace = i;
        }
    }

    const vec4 tmpLightDir{-lightDir, 1.0f};

    const auto update = [&](PropagationParameters& params, int face) {
        const auto [axis, light] = permutationMatrices(face);
        params.axisPermutation = axis;
        params.axisPermutationLight = light;
        params.axisPermutationINV = glm::inverse(axis);
        params.permutedLightDirection = light * tmpLightDir;
    };
    update(propParams_[0], closestFace);
    update(propParams_[1], secondClosestFace);

    blendingFactor_ = 1.0f - (2.0f * std::acos(closestVal) / std::numbers::pi_v<float>);
}

size3_t LightVolumeGL::outputDimensions(const size3_t& inputDimensions) const {
    return inputDimensions / size3_t{static_cast<std::size_t>(volumeSizeOption_.get())};
}

DataFormatId LightVolumeGL::lightVolumeFormat() const {
    if (supportColoredLight_) {
        return floatPrecision_ ? DataVec4Float32::id() : DataVec4UInt8::id();
    } else {
        return floatPrecision_ ? DataFloat32::id() : DataUInt8::id();
    }
}

const vec4& LightVolumeGL::borderColor() const {
    return supportColoredLight_ ? lightColor_ : defaultBorderColor_;
}

}  // namespace inviwo
