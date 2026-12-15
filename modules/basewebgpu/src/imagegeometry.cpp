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

#include <algorithm>
#include <array>
#include <cmath>
#include <ranges>

namespace inviwo::webgpu {

namespace {

enum class Filter : uint32_t { Nearest, Bilinear, Bicubic };

Filter interpolation(const Image& image) {
    return image.getColorLayer()->getInterpolation() == InterpolationType::Linear ? Filter::Bilinear
                                                                                  : Filter::Nearest;
}

struct ImageDraw {
    // Sample relative to the unclipped rectangle even when only part is visible.
    ivec4 viewport;
    std::optional<uvec4> clip{};
    std::optional<uvec4> region{};
    std::optional<Filter> filter{};
    bool clear = true;
    bool swizzle = true;
    bool blend = false;
    vec4 border{0};
};

void drawImage(ShaderSource& shader, const Image& input, ImageWebGPU& dst, const ImageDraw& draw) {
    const auto& layer = *input.getColorLayer();
    checkSampleFormat(*layer.getDataFormat());
    const auto& src = *input.getRepresentation<ImageWebGPU>();
    const std::array textures{&src.layer(LayerType::Color).resource(),
                              &src.layer(LayerType::Depth).resource(),
                              &src.layer(LayerType::Picking).resource()};
    const auto wrap = layer.getWrapping();
    struct alignas(16) Params {
        ivec4 viewport;
        uvec4 region;
        uvec4 channels;
        uvec2 wrapping;
        Filter mode;
        uint32_t blend;
        vec4 border;
    };
    static_assert(sizeof(Params) == 80);
    const Params params{draw.viewport,
                        draw.region.value_or(uvec4{0, 0, uvec2{input.getDimensions()}}),
                        draw.swizzle ? sampleChannels(layer) : uvec4{0, 1, 2, 3},
                        {static_cast<uint32_t>(wrap[0]), static_cast<uint32_t>(wrap[1])},
                        draw.filter.value_or(interpolation(input)),
                        draw.blend ? 1u : 0u,
                        draw.border};
    render(attachments(dst), {.label = shader.label(),
                              .shader = shader.source(),
                              .uniforms = uniforms(params),
                              .textures = textures,
                              .depth = DepthMode::Replace,
                              .blend = draw.blend ? BlendMode::SourceAlpha : BlendMode::Disabled,
                              .clear = draw.clear,
                              .viewport = draw.clip.value_or(uvec4{draw.viewport})});
}

void drawEmpty(ShaderSource& noise, ImageWebGPU& dst, uvec4 rect, bool clear) {
    render(attachments(dst),
           {.label = noise.label(), .shader = noise.source(), .clear = clear, .viewport = rect});
}

void drawSplitters(ShaderSource& shader, ImageWebGPU& dst, uvec2 dims,
                   const SplitterSettings& settings, SplitterInteraction& interaction,
                   splitter::Direction direction, const auto& positions) {
    interaction.configure(direction, settings.enabled() ? std::ranges::size(positions) : 0);
    if (!settings.enabled()) return;
    const bool horizontal = direction == splitter::Direction::Horizontal;
    struct alignas(16) Params {
        vec4 dimensions;
        vec4 style;
        vec4 color;
        vec4 background;
        vec4 hover;
        vec4 picking;
    };
    int index = 0;
    for (const auto value : positions) {
        const float position = static_cast<float>(value);
        const float arrow = interaction.hovered() == index ? settings.getTriangleSize() : 0.f;
        const Params params{{vec2{dims}, position, horizontal ? 1.f : 0.f},
                            {settings.getWidth(), settings.getLength(), arrow,
                             static_cast<float>(settings.getStyle())},
                            settings.getColor(),
                            settings.getBackgroundColor(),
                            settings.getHoverColor(),
                            {interaction.mapper().getColor(index), 1.f}};
        // Restrict fragment work to the strip around the divider, including
        // the round outline, antialiasing and optional hover arrows.
        const float extent =
            std::max(0.5f * settings.getWidth() + 3.f, arrow > 0.f ? 16.f + arrow : 0.f);
        const auto axis = horizontal ? 1 : 0;
        const auto center = (horizontal ? 1.f - position : position) * dims[axis];
        uvec4 clip{0, 0, dims};
        clip[axis] = static_cast<unsigned>(std::max(0.f, std::floor(center - extent)));
        clip[axis + 2] =
            std::min(dims[axis], static_cast<unsigned>(std::ceil(center + extent))) - clip[axis];
        render(attachments(dst), {.label = shader.label(),
                                  .shader = shader.source(),
                                  .uniforms = uniforms(params),
                                  .depth = DepthMode::Replace,
                                  .blend = BlendMode::SourceOver,
                                  .clear = false,
                                  .viewport = clip});
        ++index;
    }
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
    drawImage(
        shader, input, *result->getEditableRepresentation<ImageWebGPU>(),
        {.viewport = {0, 0, ivec2{size}}, .region = region, .filter = filter, .swizzle = false});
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
            drawImage(shader_, *src, dst, {.viewport = ivec4{rect}, .clear = clear});
        } else {
            drawEmpty(noise_, dst, rect, clear);
        }
        clear = false;
    }
    outport_.setData(image);
}

Layout::Layout(InviwoApplication* app, layout::Arrangement arrangement)
    : ColumnRowLayoutBase{arrangement, layout::Rounding::Edges, OutportDeterminesSize::Yes}
    , shader_{app, *this, "resample.wgsl"}
    , noise_{app, *this, "emptyview.wgsl"}
    , splitter_{app, *this, "splitter.wgsl"} {
    isReady_.setUpdate(renderReady(app, getDefaultIsReadyUpdater(this)));
    const auto refresh = [this]() { invalidate(InvalidationLevel::InvalidOutput); };
    horizontal_.setInvalidateAction(refresh);
    vertical_.setInvalidateAction(refresh);
    horizontal_.setDragAction([this](float pos, int i) { horizontalSplitters_.set(i, pos); });
    vertical_.setDragAction([this](float pos, int i) { verticalSplitters_.set(i, pos); });
}

void Layout::process() {
    const auto& inputs = images();
    const auto size = outport_.getDimensions();
    auto image = std::make_shared<Image>(size);
    auto& dst = *image->getEditableRepresentation<ImageWebGPU>();
    bool clear = true;
    for (const auto& [input, view] : std::views::zip(inputs, views())) {
        if (view.empty()) continue;
        if (input) {
            // Fit a fixed image or a sequence element inside its cell without
            // allocating an intermediate resized representation.
            const dvec2 src{input->getDimensions()};
            const auto scale = dvec2{view.size} / src;
            const auto extent =
                glm::max(ivec2{1}, ivec2{glm::round(src * std::min(scale.x, scale.y))});
            const auto origin = view.pos + (view.size - extent) / 2;
            drawImage(shader_, *input, dst, {.viewport = {origin, extent}, .clear = clear});
        } else {
            drawEmpty(noise_, dst, {view.pos, view.size}, clear);
        }
        clear = false;
    }
    if (clear) clearImage(dst, vec4{0});
    drawSplitters(splitter_, dst, uvec2{size}, splitterSettings_, horizontal_,
                  splitter::Direction::Horizontal, horizontalSplitters_.splits());
    drawSplitters(splitter_, dst, uvec2{size}, splitterSettings_, vertical_,
                  splitter::Direction::Vertical, verticalSplitters_.splits());
    outport_.setData(image);
}

const ProcessorInfo RowLayout::processorInfo_{
    "org.inviwo.webgpu.RowLayout",
    "Row Layout (WebGPU)",
    "Image Operation",
    CodeState::Experimental,
    Tag{"WebGPU"} | Tag{"Layout"},
    "Arrange images from left to right. Drag a divider to resize adjacent views."_help};
const ProcessorInfo& RowLayout::getProcessorInfo() const { return processorInfo_; }
RowLayout::RowLayout(InviwoApplication* app) : Layout{app, layout::Arrangement::Row} {}

const ProcessorInfo ColumnLayout::processorInfo_{
    "org.inviwo.webgpu.ColumnLayout",
    "Column Layout (WebGPU)",
    "Image Operation",
    CodeState::Experimental,
    Tag{"WebGPU"} | Tag{"Layout"},
    "Stack images from top to bottom. Drag a divider to resize adjacent views."_help};
const ProcessorInfo& ColumnLayout::getProcessorInfo() const { return processorInfo_; }
ColumnLayout::ColumnLayout(InviwoApplication* app) : Layout{app, layout::Arrangement::Column} {}

const ProcessorInfo GridLayout::processorInfo_{
    "org.inviwo.webgpu.GridLayout",
    "Grid Layout (WebGPU)",
    "Image Operation",
    CodeState::Experimental,
    Tag{"WebGPU"} | Tag{"Layout"},
    "Fill a square grid from top to bottom, one column at a time. Drag a divider to resize adjacent views."_help};
const ProcessorInfo& GridLayout::getProcessorInfo() const { return processorInfo_; }
GridLayout::GridLayout(InviwoApplication* app) : Layout{app, layout::Arrangement::Grid} {}

const ProcessorInfo SplitImage::processorInfo_{
    "org.inviwo.webgpu.SplitImage",
    "Split Image (WebGPU)",
    "Image Operation",
    CodeState::Experimental,
    Tag{"WebGPU"},
    "Compare two aligned images. Drag the divider to reveal more of either input."_help};
const ProcessorInfo& SplitImage::getProcessorInfo() const { return processorInfo_; }

SplitImage::SplitImage(InviwoApplication* app)
    : RenderProcessor{app}
    , direction_{"splitDirection",
                 "Split Direction",
                 {{"vertical", "Vertical", splitter::Direction::Vertical},
                  {"horizontal", "Horizontal", splitter::Direction::Horizontal}}}
    , shader_{app, *this, "resample.wgsl"}
    , noise_{app, *this, "emptyview.wgsl"}
    , splitter_{app, *this, "splitter.wgsl"} {
    first_.setOptional(true);
    second_.setOptional(true);
    addPorts(first_, second_, output_);
    addProperties(direction_, position_, handle_);
    interaction_.setInvalidateAction([this]() { invalidate(InvalidationLevel::InvalidOutput); });
    interaction_.setDragAction([this](float pos, int) { position_.set(pos); });
}

void SplitImage::process() {
    const auto size = output_.getDimensions();
    const uvec2 dims{size};
    auto image = std::make_shared<Image>(size);
    auto& dst = *image->getEditableRepresentation<ImageWebGPU>();
    bool clear = true;
    const auto pane = [&](const ImageInport& port, uvec4 clip) {
        if (clip.z == 0 || clip.w == 0) return;
        if (port.isReady() && port.hasData()) {
            // Both inputs use the whole output grid. Moving the divider only
            // changes which part of each image is visible.
            drawImage(shader_, *port.getData(), dst,
                      {.viewport = {0, 0, ivec2{dims}}, .clip = clip, .clear = clear});
        } else {
            drawEmpty(noise_, dst, clip, clear);
        }
        clear = false;
    };
    const bool horizontal = direction_.get() == splitter::Direction::Horizontal;
    if (horizontal) {
        const auto top = static_cast<uint32_t>(position_.get() * dims.y);
        pane(first_, {0, dims.y - top, dims.x, top});
        pane(second_, {0, 0, dims.x, dims.y - top});
    } else {
        const auto left = static_cast<uint32_t>(position_.get() * dims.x);
        pane(first_, {0, 0, left, dims.y});
        pane(second_, {left, 0, dims.x - left, dims.y});
    }

    drawSplitters(splitter_, dst, dims, handle_, interaction_, direction_.get(),
                  std::array{position_.get()});
    output_.setData(image);
}

const ProcessorInfo ImageOverlay::processorInfo_{
    "org.inviwo.webgpu.ImageOverlay",
    "Image Overlay (WebGPU)",
    "Image Operation",
    CodeState::Experimental,
    Tag{"WebGPU"},
    "Place an optional image over a main view. Enable overlay interaction to forward pointer events."_help};
const ProcessorInfo& ImageOverlay::getProcessorInfo() const { return processorInfo_; }

ImageOverlay::ImageOverlay(InviwoApplication* app)
    : ImageOverlayBase{std::make_unique<ImageOverlayProperty>("overlay", "Overlay"),
                       OutportDeterminesSize::Yes}
    , shader_{app, *this, "resample.wgsl"} {
    isReady_.setUpdate(renderReady(app, getDefaultIsReadyUpdater(this)));
}

void ImageOverlay::process() {
    const auto main = inport_.getData();
    if (!enabled_) {
        outport_.setData(main);
        return;
    }
    const auto size = outport_.getDimensions();
    const ivec2 dims{size};
    updateViewports(dims);
    auto image = std::make_shared<Image>(size);
    auto& dst = *image->getEditableRepresentation<ImageWebGPU>();
    drawImage(shader_, *main, dst, {.viewport = {0, 0, dims}});
    if (overlayPort_.isReady() && overlayPort_.hasData()) {
        const auto view = overlayProperty_->getViewport();
        const int border = border_.isChecked() ? borderWidth_.get() : 0;
        const ivec2 origin{view.x, view.y};
        const ivec2 extent{view.z, view.w};
        const auto lo = glm::max(origin - border, ivec2{0});
        const auto hi = glm::min(origin + extent + border, dims);
        if (glm::all(glm::greaterThan(hi, lo)) && glm::all(glm::greaterThan(extent, ivec2{0}))) {
            drawImage(
                shader_, *overlayPort_.getData(), dst,
                {.viewport = view,
                 .clip = uvec4{lo, hi - lo},
                 .clear = false,
                 .blend = overlayProperty_->getBlendMode() == ImageOverlayProperty::BlendMode::Over,
                 .border = borderColor_.get()});
        }
    }
    outport_.setData(image);
}

}  // namespace inviwo::webgpu
