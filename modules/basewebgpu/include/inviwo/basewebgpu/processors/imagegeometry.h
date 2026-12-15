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
#include <modules/base/processors/columnrowlayoutbase.h>
#include <modules/base/processors/imagelayoutbase.h>
#include <modules/base/processors/imageoverlaybase.h>
#include <modules/base/processors/imagesubsetbase.h>
#include <modules/base/interaction/splitterinteraction.h>
#include <modules/base/properties/splitterproperty.h>

#include <optional>

namespace inviwo::webgpu {

class IVW_MODULE_BASEWEBGPU_API ImageResample : public RenderProcessor {
public:
    explicit ImageResample(InviwoApplication* app);
    static const ProcessorInfo processorInfo_;
    const ProcessorInfo& getProcessorInfo() const override;
    void process() override;
    void propagateEvent(Event* event, Outport* source) override;

private:
    ImageInport input_{"inputImage", true};
    ImageOutport output_{"outputImage", false};
    OptionPropertyInt interpolation_;
    OptionPropertyInt sizeMode_;
    IntVec2Property resolution_{"targetResolution", "Target Resolution", ivec2{256}, ivec2{1},
                                ivec2{4096}};
    ShaderSource shader_;
    std::optional<size2_t> requested_;
};

class IVW_MODULE_BASEWEBGPU_API ImageScaling : public RenderProcessor {
public:
    explicit ImageScaling(InviwoApplication* app);
    static const ProcessorInfo processorInfo_;
    const ProcessorInfo& getProcessorInfo() const override;
    void process() override;
    void propagateEvent(Event* event, Outport* source) override;
    void deserialize(Deserializer& d) override;

private:
    bool resizeInput();
    ImageInport input_{"inport", true};
    ImageOutport output_{"outport"};
    BoolProperty enabled_{"enabled", "Enabled", true};
    OptionPropertyDouble factor_;
    DoubleProperty custom_{"customFactor", "Custom Factor",
                           util::ordinalScale(1.0, 32.0).setMin(1.0 / 32.0)};
    IntSize2Property absolute_{"absoluteSize", "Absolute Size",
                               util::ordinalCount(size2_t{200}, size2_t{4096}).setMin(size2_t{1})};
    ShaderSource shader_;
    std::optional<size2_t> requested_;
    bool deserializing_ = false;
};

class IVW_MODULE_BASEWEBGPU_API ImageSubset : public ImageSubsetBase {
public:
    explicit ImageSubset(InviwoApplication* app);
    static const ProcessorInfo processorInfo_;
    const ProcessorInfo& getProcessorInfo() const override;

private:
    void renderSubset(const Image& image, size2_t offset, size2_t dimensions) override;
    ShaderSource shader_;
};

class IVW_MODULE_BASEWEBGPU_API ImageLayout : public ImageLayoutBase {
public:
    explicit ImageLayout(InviwoApplication* app);
    static const ProcessorInfo processorInfo_;
    const ProcessorInfo& getProcessorInfo() const override;
    void process() override;

private:
    ShaderSource shader_;
    ShaderSource noise_;
};

class IVW_MODULE_BASEWEBGPU_API Layout : public ColumnRowLayoutBase {
public:
    void process() override;

protected:
    Layout(InviwoApplication* app, layout::Arrangement arrangement);

private:
    SplitterInteraction horizontal_{this};
    SplitterInteraction vertical_{this};
    ShaderSource shader_;
    ShaderSource noise_;
    ShaderSource splitter_;
};

class IVW_MODULE_BASEWEBGPU_API RowLayout : public Layout {
public:
    explicit RowLayout(InviwoApplication* app);
    static const ProcessorInfo processorInfo_;
    const ProcessorInfo& getProcessorInfo() const override;
};

class IVW_MODULE_BASEWEBGPU_API ColumnLayout : public Layout {
public:
    explicit ColumnLayout(InviwoApplication* app);
    static const ProcessorInfo processorInfo_;
    const ProcessorInfo& getProcessorInfo() const override;
};

class IVW_MODULE_BASEWEBGPU_API GridLayout : public Layout {
public:
    explicit GridLayout(InviwoApplication* app);
    static const ProcessorInfo processorInfo_;
    const ProcessorInfo& getProcessorInfo() const override;
};

class IVW_MODULE_BASEWEBGPU_API SplitImage : public RenderProcessor {
public:
    explicit SplitImage(InviwoApplication* app);
    static const ProcessorInfo processorInfo_;
    const ProcessorInfo& getProcessorInfo() const override;
    void process() override;

private:
    ImageInport first_{"inputA", true};
    ImageInport second_{"inputB", true};
    ImageOutport output_{"outport"};
    OptionProperty<splitter::Direction> direction_;
    FloatProperty position_{"splitPosition",
                            "Split Position",
                            0.5f,
                            {0.f, ConstraintBehavior::Immutable},
                            {1.f, ConstraintBehavior::Immutable}};
    SplitterProperty handle_{"handlebarWidget", "Handle Bar", true, splitter::Style::Handle};
    SplitterInteraction interaction_{this};
    ShaderSource shader_;
    ShaderSource noise_;
    ShaderSource splitter_;
};

class IVW_MODULE_BASEWEBGPU_API ImageOverlay : public ImageOverlayBase {
public:
    explicit ImageOverlay(InviwoApplication* app);
    static const ProcessorInfo processorInfo_;
    const ProcessorInfo& getProcessorInfo() const override;
    void process() override;

private:
    ShaderSource shader_;
};

}  // namespace inviwo::webgpu
