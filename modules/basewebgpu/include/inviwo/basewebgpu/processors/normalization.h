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
#include <inviwo/webgpu/image/layercompute.h>
#include <inviwo/core/properties/minmaxproperty.h>

#include <optional>

namespace inviwo::webgpu {

class IVW_MODULE_BASEWEBGPU_API Normalization : public RenderProcessor {
protected:
    enum class Input { Image, Layer };
    Normalization(InviwoApplication* app, Input input);
    void normalize(const Layer& input, Layer& output, bool changed);
    void invalidateRanges() { ranges_.reset(); }

private:
    Input input_;
    BoolProperty separate_;
    BoolProperty signNormalized_{"signNormalized", "Sign Normalized", false};
    BoolProperty manual_{"useManualRange", "Use Manual Range", false};
    DoubleMinMaxProperty range_;
    DoubleVec4Property dataMin_;
    DoubleVec4Property dataMax_;
    ShaderSource shader_;
    std::optional<ChannelRanges> ranges_;
};

class IVW_MODULE_BASEWEBGPU_API ImageNormalizationProcessor : public Normalization {
public:
    explicit ImageNormalizationProcessor(InviwoApplication* app);
    static const ProcessorInfo processorInfo_;
    const ProcessorInfo& getProcessorInfo() const override;
    void process() override;

private:
    ImageInport inport_{"inputImage", true};
    ImageOutport outport_{"outputImage", false};
};

class IVW_MODULE_BASEWEBGPU_API LayerNormalization : public Normalization {
public:
    explicit LayerNormalization(InviwoApplication* app);
    static const ProcessorInfo processorInfo_;
    const ProcessorInfo& getProcessorInfo() const override;
    void process() override;

private:
    LayerInport inport_{"inport"};
    LayerOutport outport_{"outport"};
    BoolProperty enabled_{"enabled", "Enabled", true};
};

}  // namespace inviwo::webgpu
