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

namespace inviwo::webgpu {

/** Neighborhood filters using integral texel coordinates and explicit border handling. */
class IVW_MODULE_BASEWEBGPU_API ImageStencil : public RenderProcessor {
protected:
    explicit ImageStencil(InviwoApplication* app);
    ImageInport inport_{"inputImage", true};
    ImageOutport outport_{"outputImage", false};
    ShaderSource shader_;
};

class IVW_MODULE_BASEWEBGPU_API ImageGradient : public ImageStencil {
public:
    explicit ImageGradient(InviwoApplication* app);
    static const ProcessorInfo processorInfo_;
    const ProcessorInfo& getProcessorInfo() const override;
    void process() override;

private:
    OptionPropertyInt channel_{"channel", "Channel", util::enumeratedOptions("Channel", 4)};
};

class IVW_MODULE_BASEWEBGPU_API LayerGradient : public RenderProcessor {
public:
    explicit LayerGradient(InviwoApplication* app);
    static const ProcessorInfo processorInfo_;
    const ProcessorInfo& getProcessorInfo() const override;
    void process() override;

private:
    LayerInport inport_{"inport"};
    LayerOutport outport_{"outport"};
    BoolProperty enabled_{"enabled", "Enabled", true};
    OptionPropertyInt channel_{"channel", "Channel", util::enumeratedOptions("Channel", 4)};
    ShaderSource shader_;
};

class IVW_MODULE_BASEWEBGPU_API Jacobian2D : public ImageStencil {
public:
    explicit Jacobian2D(InviwoApplication* app);
    static const ProcessorInfo processorInfo_;
    const ProcessorInfo& getProcessorInfo() const override;
    void process() override;

private:
    BoolProperty renormalization_{"renormalization", "Renormalization", true};
};

class IVW_MODULE_BASEWEBGPU_API FindEdges : public ImageStencil {
public:
    explicit FindEdges(InviwoApplication* app);
    static const ProcessorInfo processorInfo_;
    const ProcessorInfo& getProcessorInfo() const override;
    void process() override;

private:
    FloatProperty alpha_{"alpha",
                         "Alpha",
                         0.5f,
                         {0.0f, ConstraintBehavior::Ignore},
                         {1.0f, ConstraintBehavior::Ignore}};
};

class IVW_MODULE_BASEWEBGPU_API ImageHighPass : public ImageStencil {
public:
    explicit ImageHighPass(InviwoApplication* app);
    static const ProcessorInfo processorInfo_;
    const ProcessorInfo& getProcessorInfo() const override;
    void process() override;

private:
    IntProperty kernelSize_{"kernelSize",
                            "Kernel Size",
                            3,
                            {1, ConstraintBehavior::Immutable},
                            {15, ConstraintBehavior::Immutable},
                            2};
    BoolProperty sharpen_{"sharpen", "Sharpen", false};
};

class IVW_MODULE_BASEWEBGPU_API ImageLowPass : public ImageStencil {
public:
    explicit ImageLowPass(InviwoApplication* app);
    static const ProcessorInfo processorInfo_;
    const ProcessorInfo& getProcessorInfo() const override;
    void process() override;

private:
    IntProperty kernelSize_{"kernelSize",
                            "Kernel Size",
                            3,
                            {1, ConstraintBehavior::Immutable},
                            {25, ConstraintBehavior::Immutable},
                            1};
    BoolProperty gaussian_{"gaussian", "Use Gaussian weights", true};
    FloatProperty sigma_{"sigma",
                         "Sigma",
                         1.0f,
                         {0.0f, ConstraintBehavior::Immutable},
                         {100.0f, ConstraintBehavior::Immutable},
                         0.1f};
};

}  // namespace inviwo::webgpu
