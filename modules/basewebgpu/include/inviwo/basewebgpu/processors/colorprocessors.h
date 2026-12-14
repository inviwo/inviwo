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

#include <array>
#include <memory>

namespace inviwo::webgpu {

enum class ColorOperation { Grayscale, Gamma, Binary, Mapping, Select };
class ColorTransform;

/** Fullscreen color operations on the first layer, preserving all other layers. */
class IVW_MODULE_BASEWEBGPU_API ImageFilter : public RenderProcessor {
public:
    ~ImageFilter() override;
    void process() override;

protected:
    ImageFilter(InviwoApplication* app, ColorOperation operation);

private:
    ImageInport inport_{"inputImage", true};
    ImageOutport outport_{"outputImage", false};
    std::unique_ptr<ColorTransform> transform_;
};

class IVW_MODULE_BASEWEBGPU_API LayerFilter : public RenderProcessor {
public:
    ~LayerFilter() override;
    void process() override;

protected:
    LayerFilter(InviwoApplication* app, ColorOperation operation);

private:
    LayerInport inport_{"inport"};
    LayerOutport outport_{"outport"};
    BoolProperty enabled_{"enabled", "Enabled", true};
    std::unique_ptr<ColorTransform> transform_;
};

class IVW_MODULE_BASEWEBGPU_API ImageGrayscale : public ImageFilter {
public:
    explicit ImageGrayscale(InviwoApplication* app);
    static const ProcessorInfo processorInfo_;
    const ProcessorInfo& getProcessorInfo() const override;
};

class IVW_MODULE_BASEWEBGPU_API LayerGrayscale : public LayerFilter {
public:
    explicit LayerGrayscale(InviwoApplication* app);
    static const ProcessorInfo processorInfo_;
    const ProcessorInfo& getProcessorInfo() const override;
};

class IVW_MODULE_BASEWEBGPU_API ImageGamma : public ImageFilter {
public:
    explicit ImageGamma(InviwoApplication* app);
    static const ProcessorInfo processorInfo_;
    const ProcessorInfo& getProcessorInfo() const override;
};

class IVW_MODULE_BASEWEBGPU_API ImageBinary : public ImageFilter {
public:
    explicit ImageBinary(InviwoApplication* app);
    static const ProcessorInfo processorInfo_;
    const ProcessorInfo& getProcessorInfo() const override;
};

class IVW_MODULE_BASEWEBGPU_API LayerBinary : public LayerFilter {
public:
    explicit LayerBinary(InviwoApplication* app);
    static const ProcessorInfo processorInfo_;
    const ProcessorInfo& getProcessorInfo() const override;
};

class IVW_MODULE_BASEWEBGPU_API ImageColorMapping : public ImageFilter {
public:
    explicit ImageColorMapping(InviwoApplication* app);
    static const ProcessorInfo processorInfo_;
    const ProcessorInfo& getProcessorInfo() const override;
};

class IVW_MODULE_BASEWEBGPU_API LayerColorMapping : public LayerFilter {
public:
    explicit LayerColorMapping(InviwoApplication* app);
    static const ProcessorInfo processorInfo_;
    const ProcessorInfo& getProcessorInfo() const override;
};

class IVW_MODULE_BASEWEBGPU_API ImageChannelSelect : public ImageFilter {
public:
    explicit ImageChannelSelect(InviwoApplication* app);
    static const ProcessorInfo processorInfo_;
    const ProcessorInfo& getProcessorInfo() const override;
};

class IVW_MODULE_BASEWEBGPU_API ImageChannelCombine : public RenderProcessor {
public:
    explicit ImageChannelCombine(InviwoApplication* app);
    static const ProcessorInfo processorInfo_;
    const ProcessorInfo& getProcessorInfo() const override;
    void process() override;

private:
    std::array<ImageInport, 4> ports_;
    ImageOutport outport_{"outport", false};
    std::array<OptionPropertyInt, 4> channels_;
    FloatProperty alpha_{"alpha", "Alpha", 1.0f, 0.0f, 1.0f, 0.01f};
    ShaderSource shader_;
};

class IVW_MODULE_BASEWEBGPU_API ImageLayer : public RenderProcessor {
public:
    explicit ImageLayer(InviwoApplication* app);
    static const ProcessorInfo processorInfo_;
    const ProcessorInfo& getProcessorInfo() const override;
    void process() override;

private:
    ImageInport input_{"inport"};
    ImageOutport output_{"outport"};
    OptionPropertyInt selected_;
    ShaderSource shader_;
};

class IVW_MODULE_BASEWEBGPU_API ImageCompositeProcessor : public RenderProcessor {
public:
    explicit ImageCompositeProcessor(InviwoApplication* app);
    static const ProcessorInfo processorInfo_;
    const ProcessorInfo& getProcessorInfo() const override;
    void process() override;

private:
    ImageInport first_{"imageInport1"};
    ImageInport second_{"imageInport2"};
    ImageOutport output_{"outport"};
    ShaderSource shader_;
};

class IVW_MODULE_BASEWEBGPU_API ImageMixer : public RenderProcessor {
public:
    explicit ImageMixer(InviwoApplication* app);
    static const ProcessorInfo processorInfo_;
    const ProcessorInfo& getProcessorInfo() const override;
    void process() override;

private:
    ImageInport first_{"inport0"};
    ImageInport second_{"inport1"};
    ImageOutport output_{"outport"};
    OptionPropertyInt mode_;
    FloatProperty weight_{"weight", "Weight", 0.5f, 0.0f, 1.0f, 0.01f};
    BoolProperty clamp_{"clamp", "Clamp values to zero and one", false};
    ShaderSource shader_;
};

}  // namespace inviwo::webgpu
