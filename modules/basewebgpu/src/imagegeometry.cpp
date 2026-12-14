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

#include <inviwo/basewebgpu/processors/imagegeometry.h>
#include "renderutils.h"

#include <inviwo/webgpu/image/layerwebgpu.h>
#include <inviwo/core/datastructures/image/layer.h>
#include <inviwo/core/interaction/events/gestureevent.h>
#include <inviwo/core/interaction/events/mouseinteractionevent.h>
#include <inviwo/core/interaction/events/pickingevent.h>
#include <inviwo/core/interaction/events/resizeevent.h>
#include <inviwo/core/interaction/events/touchevent.h>
#include <inviwo/core/util/exception.h>
#include <inviwo/core/util/raiiutils.h>

#include <array>
#include <cmath>

namespace inviwo::webgpu {

namespace {

enum class Filter : uint32_t { Nearest, Bilinear, Bicubic };

Filter interpolation(const Image& image) {
    return image.getColorLayer()->getInterpolation() == InterpolationType::Linear ? Filter::Bilinear
                                                                                  : Filter::Nearest;
}

void drawImage(ShaderSource& shader, const Image& input, ImageWebGPU& dst, uvec4 viewport,
               Filter filter, bool clear, bool applySwizzle, std::optional<uvec4> region = {}) {
    const auto& layer = *input.getColorLayer();
    checkSampleFormat(*layer.getDataFormat());
    const auto& src = *input.getRepresentation<ImageWebGPU>();
    const std::array textures{&src.layer(LayerType::Color).resource(),
                              &src.layer(LayerType::Depth).resource(),
                              &src.layer(LayerType::Picking).resource()};
    const auto wrap = layer.getWrapping();
    struct alignas(16) Params {
        uvec4 viewport;
        uvec4 region;
        uvec4 channels;
        uvec2 wrapping;
        Filter mode;
        uint32_t padding;
    };
    static_assert(sizeof(Params) == 64);
    const Params params{viewport,
                        region.value_or(uvec4{0, 0, uvec2{input.getDimensions()}}),
                        applySwizzle ? sampleChannels(layer) : uvec4{0, 1, 2, 3},
                        {static_cast<uint32_t>(wrap[0]), static_cast<uint32_t>(wrap[1])},
                        filter,
                        0};
    render(attachments(dst), {.label = shader.label(),
                              .shader = shader.source(),
                              .uniforms = uniforms(params),
                              .textures = textures,
                              .clear = clear,
                              .viewport = viewport});
}

std::shared_ptr<Image> resample(ShaderSource& shader, const Image& input, size2_t size,
                                Filter filter, std::optional<size2_t> crop = {}) {
    // As in ImageGLProcessor, process the first color layer. Store the original
    // components and keep its swizzle and physical coordinate system.
    const auto& color = *input.getColorLayer();
    auto layer = std::make_shared<Layer>(color, noData, LayerConfig{.dimensions = size});
    layer->copyMetaDataFrom(color);
    std::optional<uvec4> region;
    if (crop) {
        region = uvec4{uvec2{*crop}, uvec2{size}};
        // Keep the selected texels at their original positions in model space.
        const dvec2 inputSize{input.getDimensions()};
        const auto origin = dvec2{*crop} / inputSize;
        const auto extent = dvec2{size} / inputSize;
        auto basis = color.getBasis();
        layer->setOffset(color.getOffset() + basis[0] * origin.x + basis[1] * origin.y);
        basis[0] *= extent.x;
        basis[1] *= extent.y;
        layer->setBasis(basis);
    }
    auto result = std::make_shared<Image>(layer);
    result->copyMetaDataFrom(input);
    drawImage(shader, input, *result->getEditableRepresentation<ImageWebGPU>(),
              uvec4{0, 0, uvec2{size}}, filter, true, false, region);
    return result;
}

// Rescaling preserves normalized positions. Pixel-based interaction upstream
// must see the actual input dimensions. Restore the caller's event on return.
void propagateScaled(Processor& owner, ImageInport& input, Event* event, Outport* source) {
    const auto propagate = [&]() { owner.Processor::propagateEvent(event, source); };
    if (!input.hasData()) return propagate();
    const uvec2 size{input.getData()->getDimensions()};
    auto* pe = event->getAs<PickingEvent>();
    auto* interaction = pe ? pe->getEvent() : event;
    if (!interaction) return propagate();
    const auto forward = [&](auto& e) {
        const auto original = e.canvasSize();
        e.setCanvasSize(size);
        const util::OnScopeExit restore{[&]() { e.setCanvasSize(original); }};
        propagate();
    };
    if (auto* mouse = dynamic_cast<MouseInteractionEvent*>(interaction)) {
        forward(*mouse);
    } else if (auto* gesture = interaction->getAs<GestureEvent>()) {
        forward(*gesture);
    } else if (auto* touch = interaction->getAs<TouchEvent>()) {
        const auto original = touch->canvasSize();
        for (auto& p : touch->touchPoints()) p.setCanvasSize(size);
        const util::OnScopeExit restore{[&]() {
            for (auto& p : touch->touchPoints()) p.setCanvasSize(original);
        }};
        propagate();
    } else {
        propagate();
    }
}

}  // namespace

const ProcessorInfo ImageResample::processorInfo_{"org.inviwo.webgpu.ImageResample",
                                                  "Image Resample (WebGPU)", "Image Operation",
                                                  CodeState::Experimental, Tag{"WebGPU"}};
const ProcessorInfo& ImageResample::getProcessorInfo() const { return processorInfo_; }

ImageResample::ImageResample(InviwoApplication* app)
    : RenderProcessor{app}
    , interpolation_{"interpolationType",
                     "Interpolation Type",
                     {{"bilinear", "Bilinear", 0}, {"bicubic", "Bicubic", 1}}}
    , sizeMode_{"outputSizeMode",
                "Output Size Mode",
                {{"inportDimension", "Inport Dimensions", 0},
                 {"resizeEvents", "Resize Events", 1},
                 {"custom", "Custom Dimensions", 2}}}
    , shader_{app, *this, "resample.wgsl"} {
    addPorts(input_, output_);
    addProperties(interpolation_, sizeMode_, resolution_);
    resolution_.visibilityDependsOn(sizeMode_, [](const auto& mode) { return mode.get() == 2; });
    sizeMode_.onChange([this]() { output_.setHandleResizeEvents(sizeMode_.get() == 1); });
}

void ImageResample::propagateEvent(Event* event, Outport* source) {
    if (const auto* resize = event->getAs<ResizeEvent>()) {
        requested_ = glm::max(resize->size(), size2_t{1});
        Processor::propagateEvent(event, source);
    } else {
        propagateScaled(*this, input_, event, source);
    }
}

void ImageResample::process() {
    const auto input = input_.getData();
    auto size = input->getDimensions();
    if (sizeMode_.get() == 1) size = requested_.value_or(output_.getDimensions());
    if (sizeMode_.get() == 2) size = size2_t{resolution_.get()};
    const auto filter = interpolation_.get() == 1 ? Filter::Bicubic : Filter::Bilinear;
    output_.setData(resample(shader_, *input, size, filter));
}

const ProcessorInfo ImageScaling::processorInfo_{"org.inviwo.webgpu.ImageScaling",
                                                 "Image Scaling (WebGPU)", "Image Operation",
                                                 CodeState::Experimental, Tag{"WebGPU"}};
const ProcessorInfo& ImageScaling::getProcessorInfo() const { return processorInfo_; }

ImageScaling::ImageScaling(InviwoApplication* app)
    : RenderProcessor{app}
    , factor_{"scalingFactor",
              "Scaling Factor",
              {{"one-eighth", "12.5%", 0.125},
               {"one-fourth", "25%", 0.25},
               {"one-half", "50%", 0.5},
               {"three-quarters", "75%", 0.75},
               {"one", "100%", 1.0},
               {"three-halves", "150%", 1.5},
               {"two", "200%", 2.0},
               {"four", "400%", 4.0},
               {"eight", "800%", 8.0},
               {"custom", "Custom", -1.0},
               {"absolute", "Absolute", -2.0}},
              4}
    , shader_{app, *this, "resample.wgsl"} {
    addPorts(input_, output_);
    addProperties(enabled_, factor_, custom_, absolute_);
    custom_.visibilityDependsOn(factor_, [](const auto& f) { return f.get() == -1.0; });
    absolute_.visibilityDependsOn(factor_, [](const auto& f) { return f.get() == -2.0; });
    const auto changed = [this]() { resizeInput(); };
    factor_.onChange(changed);
    enabled_.onChange(changed);
    custom_.onChange(changed);
    absolute_.onChange(changed);
}

void ImageScaling::deserialize(Deserializer& d) {
    const util::KeepTrueWhileInScope guard{&deserializing_};
    Processor::deserialize(d);
}

bool ImageScaling::resizeInput() {
    if (!requested_ || deserializing_) return false;
    auto size = *requested_;
    if (enabled_) {
        if (factor_.get() == -2.0) {
            size = absolute_.get();
        } else {
            const auto factor = factor_.get() == -1.0 ? custom_.get() : factor_.get();
            if (!std::isfinite(factor) || factor <= 0.0)
                throw Exception("Invalid image scaling factor");
            size = size2_t{dvec2{size} / factor};
        }
    }
    ResizeEvent resize{glm::max(size, size2_t{1})};
    input_.propagateEvent(&resize);
    return resize.hasBeenUsed();
}

void ImageScaling::propagateEvent(Event* event, Outport* source) {
    if (const auto* resize = event->getAs<ResizeEvent>()) {
        if (!event->markAsVisited(this)) return;
        requested_ = glm::max(resize->size(), size2_t{1});
        if (resizeInput()) event->markAsUsed();
    } else {
        propagateScaled(*this, input_, event, source);
    }
}

void ImageScaling::process() {
    const auto input = input_.getData();
    const auto size = requested_.value_or(output_.getDimensions());
    if (!enabled_ || factor_.get() == 1.0 || size == input->getDimensions()) {
        output_.setData(input);
    } else {
        output_.setData(resample(shader_, *input, size, interpolation(*input)));
    }
}

const ProcessorInfo ImageSubset::processorInfo_{"org.inviwo.webgpu.ImageSubset",
                                                "Image Subset (WebGPU)", "Image Operation",
                                                CodeState::Experimental, Tag{"WebGPU"}};
const ProcessorInfo& ImageSubset::getProcessorInfo() const { return processorInfo_; }

ImageSubset::ImageSubset(InviwoApplication* app) : shader_{app, *this, "resample.wgsl"} {
    isReady_.setUpdate(renderReady(app, getDefaultIsReadyUpdater(this)));
}

void ImageSubset::renderSubset(const Image& image, size2_t offset, size2_t dimensions) {
    outport_.setData(resample(shader_, image, dimensions, Filter::Nearest, offset));
}

const ProcessorInfo ImageLayout::processorInfo_{"org.inviwo.webgpu.ImageLayout",
                                                "Image Layout (WebGPU)", "Image Operation",
                                                CodeState::Experimental, Tag{"WebGPU"}};
const ProcessorInfo& ImageLayout::getProcessorInfo() const { return processorInfo_; }

ImageLayout::ImageLayout(InviwoApplication* app)
    : shader_{app, *this, "resample.wgsl"}, noise_{app, *this, "emptyview.wgsl"} {
    isReady_.setUpdate(renderReady(app, getDefaultIsReadyUpdater(this)));
}

void ImageLayout::process() {
    const auto size = outport_.getDimensions();
    updateViewports(ivec2{size});
    auto image = std::make_shared<Image>(size);
    auto& dst = *image->getEditableRepresentation<ImageWebGPU>();
    bool clear = true;
    const auto ports = multiInport_.getConnectedOutports();
    for (size_t i = 0; i < viewManager_.size(); ++i) {
        const auto& view = viewManager_[i];
        if (view.empty()) continue;
        const uvec4 rect{view.pos, view.size};
        if (i < ports.size() && ports[i]->isReady()) {
            // Read the original even when another consumer requested a larger image.
            const auto src = static_cast<ImageOutport*>(ports[i])->getData();
            drawImage(shader_, *src, dst, rect, interpolation(*src), clear, true);
        } else {
            render(attachments(dst), {.label = noise_.label(),
                                      .shader = noise_.source(),
                                      .clear = clear,
                                      .viewport = rect});
        }
        clear = false;
    }
    outport_.setData(image);
}

}  // namespace inviwo::webgpu
