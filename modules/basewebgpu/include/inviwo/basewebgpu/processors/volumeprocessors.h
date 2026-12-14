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

#include <inviwo/core/datastructures/datamapper.h>
#include <inviwo/core/ports/volumeport.h>
#include <inviwo/core/processors/processor.h>
#include <inviwo/core/properties/boolproperty.h>
#include <inviwo/core/properties/optionproperty.h>
#include <inviwo/core/properties/ordinalproperty.h>
#include <modules/base/datastructures/volumereusecache.h>
#include <modules/base/properties/datarangeproperty.h>

namespace inviwo {
class VolumeWebGPU;

namespace webgpu {

class IVW_MODULE_BASEWEBGPU_API VolumeProcessor : public Processor {
public:
    void process() final;

protected:
    VolumeProcessor(InviwoApplication* app, std::string_view shader, VolumeConfig config,
                    bool calculateRange, bool mask = false);

    virtual void compute(const Volume& input, const VolumeWebGPU& src, VolumeWebGPU& dst) = 0;
    virtual void postProcess(Volume&) {}

    VolumeInport inport_{"inputVolume"};
    VolumeOutport outport_{"outputVolume"};
    BoolProperty calculateDataRange_;
    DataRangeProperty dataRange_;
    ShaderSource shader_;

private:
    VolumeConfig config_;
    VolumeReuseCache cache_;
    bool mask_;
};

class IVW_MODULE_BASEWEBGPU_API VectorMagnitude : public VolumeProcessor {
public:
    explicit VectorMagnitude(InviwoApplication* app);
    static const ProcessorInfo processorInfo_;
    const ProcessorInfo& getProcessorInfo() const override;

private:
    void compute(const Volume& input, const VolumeWebGPU& src, VolumeWebGPU& dst) override;
    void postProcess(Volume& volume) override;
};

class IVW_MODULE_BASEWEBGPU_API VolumeBinary : public VolumeProcessor {
public:
    explicit VolumeBinary(InviwoApplication* app);
    static const ProcessorInfo processorInfo_;
    const ProcessorInfo& getProcessorInfo() const override;

private:
    void compute(const Volume& input, const VolumeWebGPU& src, VolumeWebGPU& dst) override;
    OptionProperty<DataMapper::Space> dataSpace_;
    FloatProperty threshold_;
    OptionPropertyInt op_;
};

class IVW_MODULE_BASEWEBGPU_API VolumeDiff : public VolumeProcessor {
public:
    explicit VolumeDiff(InviwoApplication* app);
    static const ProcessorInfo processorInfo_;
    const ProcessorInfo& getProcessorInfo() const override;

private:
    void compute(const Volume& input, const VolumeWebGPU& src, VolumeWebGPU& dst) override;
    VolumeInport second_{"volume2"};
};

}  // namespace webgpu
}  // namespace inviwo
