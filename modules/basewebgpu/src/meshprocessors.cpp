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

#include <inviwo/basewebgpu/processors/meshprocessors.h>
#include "renderutils.h"

#include <inviwo/webgpu/geometry/meshwebgpu.h>
#include <inviwo/webgpu/buffer/bufferwebgpu.h>
#include <inviwo/webgpu/image/layerwebgpu.h>
#include <inviwo/webgpu/rendering/meshdrawerwebgpu.h>
#include <inviwo/core/algorithm/boundingbox.h>
#include <inviwo/core/datastructures/coordinatetransformer.h>
#include <inviwo/core/interaction/events/mouseevent.h>
#include <inviwo/core/interaction/events/pickingevent.h>
#include <inviwo/core/interaction/events/touchevent.h>
#include <inviwo/core/interaction/events/wheelevent.h>
#include <inviwo/core/util/exception.h>

#include <glm/ext/matrix_clip_space.hpp>
#include <glm/ext/matrix_transform.hpp>
#include <array>
#include <string>
#include <vector>

namespace inviwo::webgpu {

namespace {

std::shared_ptr<Image> prepareTarget(const ImageInport& background, const ImageOutport& output) {
    if (background.hasData()) {
        const auto src = background.getData();
        const auto* format = src->getDataFormat();
        if (format != DataVec4UInt8::get() && format != DataVec4Float32::get()) {
            throw Exception("Mesh background requires RGBA UInt8 or Float32");
        }
        auto image = filteredImage(*src, format);
        auto& dst =
            image->getEditableRepresentation<ImageWebGPU>()->editableLayer(LayerType::Color);
        if (!src->getRepresentation<ImageWebGPU>()
                 ->layer(LayerType::Color)
                 .copyRepresentationsTo(&dst)) {
            throw Exception("WebGPU color copy failed");
        }
        return image;
    }
    auto image = std::make_shared<Image>(output.getDimensions());
    clearImage(*image->getEditableRepresentation<ImageWebGPU>(), vec4{0});
    return image;
}

struct MeshStyle {
    vec4 color{0.75f, 0.75f, 0.75f, 1.0f};
    bool overrideColor = false;
    bool depth = true;
    bool blend = false;
    CullMode cull = CullMode::None;
    uint32_t pickingId = 0;
};

void drawMesh(ShaderSource& shader, Image& image, const Mesh& mesh, const dmat4& worldToClip,
              MeshStyle style) {
    const auto& gpu = *mesh.getRepresentation<MeshWebGPU>();
    if (gpu.vertices().empty()) return;
    const auto* positions = gpu.find(BufferType::PositionAttrib);
    if (!positions || positions->getDataFormat()->getNumericType() != NumericType::Float ||
        positions->getDataFormat()->getComponents() < 2) {
        throw Exception("WebGPU mesh requires floating point positions");
    }
    const auto* colors = gpu.find(BufferType::ColorAttrib);
    const auto* picks = gpu.find(BufferType::PickingAttrib);
    const bool vertexIds = picks && !style.pickingId;
    if (vertexIds && picks->getDataFormat() != DataUInt32::get()) {
        throw Exception("WebGPU picking IDs require UInt32");
    }
    std::vector<MeshDrawerWebGPU::Input> inputs{{BufferType::PositionAttrib, 0}};
    std::string source{shader.source()};
    source += "\n@vertex fn vertex(@location(0) p: vec4f";
    if (colors) {
        inputs.push_back({BufferType::ColorAttrib, 1});
        source += ", @location(1) c: vec4f";
    }
    if (vertexIds) {
        inputs.push_back({BufferType::PickingAttrib, 2});
        source += ", @location(2) id: u32";
    }
    source += ") -> Vertex { return transform(p, ";
    source += colors ? "c, " : "params.fallback, ";
    source += vertexIds ? "id); }" : "params.pickingId); }";

    struct alignas(16) Params {
        mat4 dataToClip;
        vec4 color;
        uvec4 options;
    };
    static_assert(sizeof(Params) == 96);
    const Params params{mat4{worldToClip * mesh.getCoordinateTransformer().getDataToWorldMatrix()},
                        style.color,
                        {style.pickingId, style.overrideColor ? 1u : 0u, 0, 0}};
    auto target = attachments(*image.getEditableRepresentation<ImageWebGPU>());
    MeshDrawerWebGPU::draw(gpu, inputs, target,
                           {.label = shader.label(),
                            .shader = source,
                            .uniforms = uniforms(params),
                            .cull = style.cull,
                            .depth = style.depth ? DepthMode::Nearest : DepthMode::Disabled,
                            .blend = style.blend ? BlendMode::SourceOver : BlendMode::Disabled,
                            .clear = false});
}

OptionPropertyInt culling(size_t selection) {
    return OptionPropertyInt{"cullFace",
                             "Cull Face",
                             {{"culldisable", "Disable", 0},
                              {"cullfront", "Front", 1},
                              {"cullback", "Back", 2},
                              {"cullfrontback", "Front & Back", 3}},
                             selection};
}

}  // namespace

const ProcessorInfo Mesh2DRenderProcessor::processorInfo_{
    "org.inviwo.webgpu.Mesh2DRenderProcessor", "Mesh 2D Renderer (WebGPU)", "Mesh Rendering",
    CodeState::Experimental, Tag{"WebGPU"}};
const ProcessorInfo& Mesh2DRenderProcessor::getProcessorInfo() const { return processorInfo_; }

const ProcessorInfo MeshRenderProcessor::processorInfo_{"org.inviwo.webgpu.MeshRenderProcessor",
                                                        "Mesh Renderer (WebGPU)", "Mesh Rendering",
                                                        CodeState::Experimental, Tag{"WebGPU"}};
const ProcessorInfo& MeshRenderProcessor::getProcessorInfo() const { return processorInfo_; }

const ProcessorInfo MeshPicking::processorInfo_{"org.inviwo.webgpu.MeshPicking",
                                                "Mesh Picking (WebGPU)", "Mesh Rendering",
                                                CodeState::Experimental, Tag{"WebGPU"}};
const ProcessorInfo& MeshPicking::getProcessorInfo() const { return processorInfo_; }

Mesh2DRenderProcessor::Mesh2DRenderProcessor(InviwoApplication* app)
    : RenderProcessor{app}, shader_{app, *this, "mesh.wgsl"} {
    addPorts(meshes_, image_, outport_);
    image_.setOptional(true);
    addProperties(depth_, frustum_);
    frustum_.addProperties(useCanvas_, left_, right_, bottom_, top_, near_, far_);
    for (auto* prop : {&left_, &right_, &bottom_, &top_}) {
        prop->readonlyDependsOn(useCanvas_, [](BoolProperty& enabled) { return enabled.get(); });
    }
}

void Mesh2DRenderProcessor::process() {
    auto image = prepareTarget(image_, outport_);
    const auto size = image->getDimensions();
    const double left = useCanvas_ ? 0.0 : left_.get();
    const double right = useCanvas_ ? static_cast<double>(size.x) : right_.get();
    const double bottom = useCanvas_ ? 0.0 : bottom_.get();
    const double top = useCanvas_ ? static_cast<double>(size.y) : top_.get();
    if (left == right || bottom == top || near_.get() == far_.get())
        throw Exception("Empty mesh frustum");
    const auto projection =
        glm::ortho(left, right, bottom, top, double(near_.get()), double(far_.get()));
    for (const auto& mesh : meshes_) {
        drawMesh(shader_, *image, *mesh, projection,
                 {.depth = depth_.get(), .blend = image->getDataFormat() == DataVec4UInt8::get()});
    }
    outport_.setData(image);
}

MeshRenderProcessor::MeshRenderProcessor(InviwoApplication* app)
    : RenderProcessor{app}
    , camera_{"camera", "Camera", util::boundingBox(meshes_)}
    , trackball_{&camera_}
    , cull_{culling(0)}
    , shader_{app, *this, "mesh.wgsl"} {
    addPorts(meshes_, image_, outport_);
    meshes_.setOptional(true);
    image_.setOptional(true);
    addProperties(camera_, geometry_, trackball_);
    geometry_.addProperties(cull_, depth_, override_, color_);
}

void MeshRenderProcessor::process() {
    auto image = prepareTarget(image_, outport_);
    if (cull_.get() != 3) {
        for (const auto& mesh : meshes_) {
            drawMesh(shader_, *image, *mesh, camera_.projectionMatrix() * camera_.viewMatrix(),
                     {.color = color_.get(),
                      .overrideColor = override_.get(),
                      .depth = depth_.get(),
                      .cull = static_cast<CullMode>(cull_.get())});
        }
    }
    outport_.setData(image);
}

MeshPicking::MeshPicking(InviwoApplication* app)
    : RenderProcessor{app}
    , cull_{culling(2)}
    , camera_{"camera", "Camera", util::boundingBox(mesh_)}
    , trackball_{&camera_}
    , picking_{this, 1, [this](PickingEvent* event) { handlePicking(event); }}
    , shader_{app, *this, "mesh.wgsl"} {
    addPorts(mesh_, image_, outport_);
    image_.setOptional(true);
    addProperties(cull_, position_, highlight_, camera_, trackball_);
}

void MeshPicking::process() {
    auto image = prepareTarget(image_, outport_);
    if (cull_.get() != 3) {
        auto matrix = camera_.projectionMatrix() * camera_.viewMatrix();
        drawMesh(shader_, *image, *mesh_.getData(), glm::translate(matrix, dvec3{position_.get()}),
                 {.color = hovered_ ? highlight_.get() : vec4{0.75f, 0.75f, 0.75f, 1},
                  .overrideColor = hovered_,
                  .cull = static_cast<CullMode>(cull_.get()),
                  .pickingId = static_cast<uint32_t>(picking_.getPickingId())});
    }
    outport_.setData(image);
}

void MeshPicking::handlePicking(PickingEvent* event) {
    if (event->getState() == PickingState::Started || event->getState() == PickingState::Finished) {
        hovered_ = event->getState() == PickingState::Started;
        invalidate(InvalidationLevel::InvalidOutput);
    }
    if (auto* wheel = event->getEventAs<WheelEvent>()) {
        const auto distance = 0.01 * (camera_.getFarPlaneDist() - camera_.getNearPlaneDist());
        position_.set(position_.get() + vec3{distance * wheel->delta().y *
                                             glm::normalize(camera_.get().getDirection())});
        event->markAsUsed();
        return;
    }
    if (event->getState() != PickingState::Updated) return;
    const auto* mouse = event->getEventAs<MouseEvent>();
    const auto* touch = event->getEventAs<TouchEvent>();
    const bool drag =
        mouse && mouse->state() == MouseState::Move && (mouse->buttonState() & MouseButton::Left);
    const bool moving = touch && !touch->touchPoints().empty() &&
                        touch->touchPoints().front().state() == TouchState::Updated;
    if (!drag && !moving) return;
    const auto unproject = [&](dvec3 ndc) {
        ndc.z = event->getPressedDepth();
        return camera_.getWorldPosFromNormalizedDeviceCoords(ndc);
    };
    position_.set(position_.get() +
                  vec3{unproject(event->getNDC()) - unproject(event->getPreviousNDC())});
    event->markAsUsed();
}

const ProcessorInfo EntryExitPoints::processorInfo_{"org.inviwo.webgpu.EntryExitPoints",
                                                    "Entry Exit Points (WebGPU)", "Mesh Rendering",
                                                    CodeState::Experimental, Tag{"WebGPU"}};
const ProcessorInfo& EntryExitPoints::getProcessorInfo() const { return processorInfo_; }

EntryExitPoints::EntryExitPoints(InviwoApplication* app)
    : RenderProcessor{app}
    , camera_{"camera", "Camera", util::boundingBox(mesh_)}
    , trackball_{&camera_}
    , endpoints_{app, *this, "endpoints.wgsl"}
    , capShader_{app, *this, "cap.wgsl"} {
    addPort(mesh_);
    addPort(entry_, "ImagePortGroup1");
    addPort(exit_, "ImagePortGroup1");
    addProperties(cap_, camera_, trackball_);
}

void EntryExitPoints::process() {
    const auto mesh = mesh_.getData();
    const auto dims = entry_.getDimensions();
    if (dims != exit_.getDimensions()) throw Exception("WebGPU entry and exit dimensions differ");
    const auto& gpu = *mesh->getRepresentation<MeshWebGPU>();
    const auto model = mesh->getCoordinateTransformer().getDataToWorldMatrix();
    const bool mirrored = glm::determinant(dmat3{model}) < 0;
    const auto transform = camera_.projectionMatrix() * camera_.viewMatrix() * model;
    const auto dataToClip = mat4{transform};
    const std::array attributes{MeshDrawerWebGPU::Input{BufferType::PositionAttrib, 0},
                                MeshDrawerWebGPU::Input{BufferType::ColorAttrib, 1}};
    const auto surface = [&](bool farthest) {
        auto image = std::make_shared<Image>(dims, DataVec4Float32::get());
        auto& dst = *image->getEditableRepresentation<ImageWebGPU>();
        RenderTarget target{dst.editableLayer(LayerType::Color),
                            &dst.editableLayer(LayerType::Depth)};
        const auto depth = farthest ? DepthMode::Farthest : DepthMode::Nearest;
        if (gpu.vertices().empty()) {
            render(target, {.label = "Empty WebGPU proxy", .shader = {}, .depth = depth});
        } else {
            MeshDrawerWebGPU::draw(gpu, attributes, target,
                                   {.label = endpoints_.label(),
                                    .shader = endpoints_.source(),
                                    .uniforms = uniforms(dataToClip),
                                    .cull = farthest != mirrored ? CullMode::Front : CullMode::Back,
                                    .depth = depth});
        }
        return image;
    };
    auto front = surface(false);
    auto back = surface(true);
    if (cap_) {
        auto capped = std::make_shared<Image>(dims, DataVec4Float32::get());
        auto& dst = *capped->getEditableRepresentation<ImageWebGPU>();
        const auto& a = *front->getRepresentation<ImageWebGPU>();
        const auto& b = *back->getRepresentation<ImageWebGPU>();
        const std::array textures{&a.layer(LayerType::Color).resource(),
                                  &a.layer(LayerType::Depth).resource(),
                                  &b.layer(LayerType::Color).resource()};
        const auto clipToData = mat4{glm::inverse(transform)};
        render({dst.editableLayer(LayerType::Color), &dst.editableLayer(LayerType::Depth)},
               {.label = capShader_.label(),
                .shader = capShader_.source(),
                .uniforms = uniforms(clipToData),
                .textures = textures});
        front = std::move(capped);
    }
    entry_.setData(front);
    exit_.setData(back);
}

}  // namespace inviwo::webgpu
