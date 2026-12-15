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

#include <inviwo/basewebgpu/basewebgpumoduledefine.h>
#include <inviwo/basewebgpu/shadersource.h>

#include <inviwo/core/datastructures/buffer/buffer.h>
#include <inviwo/core/interaction/cameratrackball.h>
#include <inviwo/core/ports/imageport.h>
#include <inviwo/core/ports/layerport.h>
#include <inviwo/core/ports/volumeport.h>
#include <inviwo/core/processors/processor.h>
#include <inviwo/core/properties/boolcompositeproperty.h>
#include <inviwo/core/properties/boolproperty.h>
#include <inviwo/core/properties/buttonproperty.h>
#include <inviwo/core/properties/cameraproperty.h>
#include <inviwo/core/properties/compositeproperty.h>
#include <inviwo/core/properties/eventproperty.h>
#include <inviwo/core/properties/optionproperty.h>
#include <inviwo/core/properties/ordinalproperty.h>
#include <inviwo/core/properties/transferfunctionproperty.h>

#include <memory>
#include <optional>

namespace inviwo {
class VolumeWebGPU;
}  // namespace inviwo

namespace inviwo::webgpu {

class IVW_MODULE_BASEWEBGPU_API RenderProcessor : public Processor {
protected:
    explicit RenderProcessor(InviwoApplication* app);
};

class IVW_MODULE_BASEWEBGPU_API RedGreenProcessor : public RenderProcessor {
public:
    explicit RedGreenProcessor(InviwoApplication* app);
    static const ProcessorInfo processorInfo_;
    const ProcessorInfo& getProcessorInfo() const override;
    void process() override;

private:
    ImageOutport red_{"outportRed"};
    ImageOutport green_{"outportGreen"};
};

class IVW_MODULE_BASEWEBGPU_API FirstIVWProcessor : public RenderProcessor {
public:
    explicit FirstIVWProcessor(InviwoApplication* app);
    static const ProcessorInfo processorInfo_;
    const ProcessorInfo& getProcessorInfo() const override;
    void process() override;

private:
    ImageOutport outport_{"outport"};
    FloatVec3Property color_{"color", "Color", vec3(1), vec3(0), vec3(1), vec3(0.1f)};
    ShaderSource shader_;
    std::shared_ptr<Buffer<vec2>> quad_;
    std::shared_ptr<Buffer<vec2>> triangle_;
};

class IVW_MODULE_BASEWEBGPU_API LayerInvert : public RenderProcessor {
public:
    explicit LayerInvert(InviwoApplication* app);
    static const ProcessorInfo processorInfo_;
    const ProcessorInfo& getProcessorInfo() const override;
    void process() override;

private:
    LayerInport inport_{"inport"};
    LayerOutport outport_{"outport"};
    BoolProperty enabled_{"enabled", "Enabled", true};
    ShaderSource shader_;
};

class IVW_MODULE_BASEWEBGPU_API ImageInvert : public RenderProcessor {
public:
    explicit ImageInvert(InviwoApplication* app);
    static const ProcessorInfo processorInfo_;
    const ProcessorInfo& getProcessorInfo() const override;
    void process() override;

private:
    ImageInport inport_{"inputImage", true};
    ImageOutport outport_{"outputImage", false};
    ShaderSource shader_;
};

class IVW_MODULE_BASEWEBGPU_API Background : public RenderProcessor {
public:
    explicit Background(InviwoApplication* app);
    static const ProcessorInfo processorInfo_;
    const ProcessorInfo& getProcessorInfo() const override;
    void process() override;

private:
    ImageInport inport_{"inport"};
    ImageOutport outport_{"outport"};
    OptionPropertyInt style_;
    FloatVec4Property color1_;
    FloatVec4Property color2_;
    IntVec2Property checkerSize_;
    ButtonProperty switchColors_{"switchColors", "Switch Colors"};
    OptionPropertyInt blend_;
    ShaderSource shader_;
    std::shared_ptr<Layer> transparent_;
};

class IVW_MODULE_BASEWEBGPU_API VolumeSlice : public RenderProcessor {
public:
    explicit VolumeSlice(InviwoApplication* app);
    static const ProcessorInfo processorInfo_;
    const ProcessorInfo& getProcessorInfo() const override;
    void process() override;

private:
    struct View {
        uvec2 axes;
        uvec2 reversed;
    };
    View view() const;
    uvec3 selectedVoxel(uvec3 dims) const;
    uvec3 voxelAt(dvec2 position, uvec2 size, uvec3 dims) const;
    void setMarker(Event* event);
    void trackPosition(Event* event);
    void updateSample(const VolumeWebGPU& field, uvec3 voxel);
    void clearSample();

    VolumeInport volume_{"volume"};
    ImageOutport outport_{"outport"};
    OptionPropertyInt axis_;
    IntProperty sliceX_{"sliceX", "X Volume Position", 128, 1, 256};
    IntProperty sliceY_{"sliceY", "Y Volume Position", 128, 1, 256};
    IntProperty sliceZ_{"sliceZ", "Z Volume Position", 128, 1, 256};
    IntProperty channel_{"channel", "Channel", 0, 0, 3};
    CompositeProperty transform_{"trafoGroup", "Transformations"};
    OptionPropertyInt rotation_;
    BoolProperty flipHorizontal_{"flipHorizontal", "Horizontal Flip", false};
    BoolProperty flipVertical_{"flipVertical", "Vertical Flip", false};
    CompositeProperty selection_{"pickGroup", "Position Selection"};
    BoolProperty posPicking_{"posPicking", "Enable Picking", false};
    BoolProperty showIndicator_{"showIndicator", "Show Position Indicator", true};
    FloatVec4Property indicatorColor_;
    FloatProperty indicatorSize_{"indicatorSize", "Indicator Size", 4.f, 0.f, 100.f, 0.01f};
    BoolCompositeProperty tfGroup_;
    TransferFunctionProperty transfer_;
    FloatProperty alphaOffset_{"alphaOffset", "Alpha Offset", 0.f, 0.f, 1.f, 0.01f};
    BoolCompositeProperty sampleQuery_;
    IntVec3Property samplePosition_;
    FloatVec4Property normalizedSample_;
    FloatVec4Property volumeSample_;
    BoolProperty handleEvents_{"handleEvents", "Handle Interaction Events", true,
                               InvalidationLevel::Valid};
    EventProperty wheel_;
    EventProperty marker_;
    EventProperty tracker_;
    std::optional<dvec2> hoverPosition_;
    std::optional<uvec3> sampledVoxel_;
    double scroll_ = 0.0;
    ShaderSource shader_;
};

class IVW_MODULE_BASEWEBGPU_API RaycasterBase : public RenderProcessor {
protected:
    RaycasterBase(InviwoApplication* app, std::string_view raySource);
    void cast(const Image* entry, const Image* exit);

private:
    VolumeInport volume_{"volume"};
    ImageOutport outport_{"outport"};
    CameraProperty camera_;
    CameraTrackball trackball_;
    IntProperty channel_{"channel", "Channel", 0, 0, 3};
    FloatProperty sampling_{"samplingRate", "Sampling Rate", 1.0f, 0.1f, 8.0f, 0.1f};
    TransferFunctionProperty transfer_{"transferFunction", "Transfer Function"};
    ShaderSource rays_;
    ShaderSource shader_;
};

class IVW_MODULE_BASEWEBGPU_API AnalyticVolumeRaycaster : public RaycasterBase {
public:
    explicit AnalyticVolumeRaycaster(InviwoApplication* app);
    static const ProcessorInfo processorInfo_;
    const ProcessorInfo& getProcessorInfo() const override;
    void process() override;
};

class IVW_MODULE_BASEWEBGPU_API VolumeRaycaster : public RaycasterBase {
public:
    explicit VolumeRaycaster(InviwoApplication* app);
    static const ProcessorInfo processorInfo_;
    const ProcessorInfo& getProcessorInfo() const override;
    void process() override;

private:
    ImageInport entry_{"entry"};
    ImageInport exit_{"exit"};
};

}  // namespace inviwo::webgpu
