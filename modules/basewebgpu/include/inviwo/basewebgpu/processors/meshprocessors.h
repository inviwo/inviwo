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

#pragma once

#include <inviwo/basewebgpu/processors/imageprocessors.h>
#include <inviwo/core/interaction/pickingmapper.h>
#include <inviwo/core/ports/meshport.h>
#include <inviwo/core/properties/compositeproperty.h>

namespace inviwo::webgpu {

class IVW_MODULE_BASEWEBGPU_API Mesh2DRenderProcessor : public RenderProcessor {
public:
    explicit Mesh2DRenderProcessor(InviwoApplication* app);
    static const ProcessorInfo processorInfo_;
    const ProcessorInfo& getProcessorInfo() const override;
    void process() override;

private:
    MeshFlatMultiInport meshes_{"inputMesh"};
    ImageInport image_{"imageInport"};
    ImageOutport outport_{"outputImage"};
    BoolProperty depth_{"enableDepthTest", "Enable Depth Test", true};
    CompositeProperty frustum_{"frustum", "Orthographic Frustum"};
    BoolProperty useCanvas_{"useCanvasDims", "Use Canvas Dimensions", false};
    FloatProperty left_{"left", "Left", util::ordinalSymmetricVector(0.0f)};
    FloatProperty right_{"right", "Right", util::ordinalSymmetricVector(1.0f)};
    FloatProperty bottom_{"bottom", "Bottom", util::ordinalSymmetricVector(0.0f)};
    FloatProperty top_{"top", "Top", util::ordinalSymmetricVector(1.0f)};
    FloatProperty near_{"near", "Near", util::ordinalSymmetricVector(-1.0f)};
    FloatProperty far_{"far", "Far", util::ordinalSymmetricVector(1.0f)};
    ShaderSource shader_;
};

class IVW_MODULE_BASEWEBGPU_API MeshRenderProcessor : public RenderProcessor {
public:
    explicit MeshRenderProcessor(InviwoApplication* app);
    static const ProcessorInfo processorInfo_;
    const ProcessorInfo& getProcessorInfo() const override;
    void process() override;

private:
    MeshFlatMultiInport meshes_{"geometry"};
    ImageInport image_{"imageInport"};
    ImageOutport outport_{"image"};
    CameraProperty camera_;
    CameraTrackball trackball_;
    CompositeProperty geometry_{"geometry", "Geometry Rendering Properties"};
    OptionPropertyInt cull_;
    BoolProperty depth_{"enableDepthTest_", "Enable Depth Test", true};
    BoolProperty override_{"overrideColorBuffer", "Override Color Buffer", false};
    FloatVec4Property color_{"overrideColor", "Override Color",
                             util::ordinalColor(0.75f, 0.75f, 0.75f, 1.0f)};
    ShaderSource shader_;
};

class IVW_MODULE_BASEWEBGPU_API MeshPicking : public RenderProcessor {
public:
    explicit MeshPicking(InviwoApplication* app);
    static const ProcessorInfo processorInfo_;
    const ProcessorInfo& getProcessorInfo() const override;
    void process() override;

private:
    void handlePicking(PickingEvent* event);
    MeshInport mesh_{"geometryInport"};
    ImageInport image_{"imageInport"};
    ImageOutport outport_{"outport"};
    OptionPropertyInt cull_;
    FloatVec3Property position_{"position", "Position", vec3{0}, vec3{-100}, vec3{100}};
    FloatVec4Property highlight_{"highlightColor", "Highlight Color",
                                 util::ordinalColor(1.0f, 0.0f, 0.0f, 1.0f)};
    CameraProperty camera_;
    CameraTrackball trackball_;
    PickingMapper picking_;
    bool hovered_ = false;
    ShaderSource shader_;
};

class IVW_MODULE_BASEWEBGPU_API EntryExitPoints : public RenderProcessor {
public:
    explicit EntryExitPoints(InviwoApplication* app);
    static const ProcessorInfo processorInfo_;
    const ProcessorInfo& getProcessorInfo() const override;
    void process() override;

private:
    MeshInport mesh_{"geometry"};
    ImageOutport entry_{"entry", DataVec4Float32::get()};
    ImageOutport exit_{"exit", DataVec4Float32::get()};
    CameraProperty camera_;
    CameraTrackball trackball_;
    BoolProperty cap_{"capNearClipping", "Cap near plane clipping", true};
    ShaderSource endpoints_;
    ShaderSource capShader_;
};

}  // namespace inviwo::webgpu
