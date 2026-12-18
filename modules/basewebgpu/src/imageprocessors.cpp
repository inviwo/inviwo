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

#include <inviwo/basewebgpu/processors/imageprocessors.h>
#include "renderutils.h"
#include <inviwo/webgpu/buffer/bufferwebgpu.h>
#include <inviwo/webgpu/image/imagewebgpu.h>
#include <inviwo/webgpu/image/layerwebgpu.h>
#include <inviwo/webgpu/rendering/renderpass.h>
#include <inviwo/webgpu/volume/volumecompute.h>
#include <inviwo/webgpu/volume/volumewebgpu.h>
#include <inviwo/webgpu/webgpucapabilities.h>

#include <inviwo/core/algorithm/boundingbox.h>
#include <inviwo/core/common/inviwoapplication.h>
#include <inviwo/core/datastructures/coordinatetransformer.h>
#include <inviwo/core/datastructures/image/image.h>
#include <inviwo/core/datastructures/image/layer.h>
#include <inviwo/core/datastructures/volume/volume.h>
#include <inviwo/core/interaction/events/eventmatcher.h>
#include <inviwo/core/interaction/events/mouseevent.h>
#include <inviwo/core/interaction/events/wheelevent.h>
#include <inviwo/core/network/networklock.h>
#include <inviwo/core/util/exception.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <array>
#include <span>
#include <vector>

namespace inviwo::webgpu {

RenderTarget attachments(ImageWebGPU& image) {
    return {image.editableLayer(LayerType::Color), &image.editableLayer(LayerType::Depth),
            &image.editableLayer(LayerType::Picking)};
}

void clearImage(ImageWebGPU& image, vec4 color) {
    render(attachments(image), {.label = "Clear image", .shader = {}, .clearColor = color});
}

// Create all layers with their original formats. Only the first color layer
// is replaced by the shader. Other layers stay on the GPU.
std::shared_ptr<Image> filteredImage(const Image& input, const DataFormatBase* format) {
    const auto& src = *input.getRepresentation<ImageWebGPU>();
    std::vector<std::shared_ptr<Layer>> colors;
    for (size_t i = 0; i < src.colorCount(); ++i) {
        const auto* layer = input.getColorLayer(i);
        auto output = std::make_shared<Layer>(
            *layer, noData,
            LayerConfig{.formatId = i == 0 ? format->getId() : layer->getDataFormatId()});
        output->copyMetaDataFrom(*layer);
        colors.push_back(std::move(output));
    }
    for (const auto* layer : {input.getDepthLayer(), input.getPickingLayer()}) {
        auto output = std::make_shared<Layer>(*layer, noData);
        output->copyMetaDataFrom(*layer);
        colors.push_back(std::move(output));
    }
    auto output = std::make_shared<Image>(std::move(colors));
    output->copyMetaDataFrom(input);
    auto& dst = *output->getEditableRepresentation<ImageWebGPU>();
    for (size_t i = 1; i < src.colorCount(); ++i) {
        if (!src.layer(LayerType::Color, i)
                 .copyRepresentationsTo(&dst.editableLayer(LayerType::Color, i))) {
            throw Exception("Could not preserve additional WebGPU color layer");
        }
    }
    for (auto type : {LayerType::Depth, LayerType::Picking}) {
        if (!src.layer(type).copyRepresentationsTo(&dst.editableLayer(type))) {
            throw Exception("Could not preserve WebGPU depth or picking");
        }
    }
    return output;
}

void checkSampleFormat(const DataFormatBase& format) {
    if (format.getRank() > 1 ||
        !((format.getNumericType() == NumericType::Float && format.getPrecision() == 32) ||
          (format.getNumericType() == NumericType::UnsignedInteger &&
           format.getPrecision() == 8))) {
        throw Exception(SourceContext{}, "WebGPU rendering supports Float32 or UInt8, got {}",
                        format.getString());
    }
}

uvec4 sampleChannels(const Layer& layer) {
    const auto swizzle = layer.getSwizzleMask();
    uvec4 result{};
    for (size_t i = 0; i < 4; ++i) {
        auto channel = swizzle[i];
        // RGB textures have a padded fourth component in WebGPU.
        if (channel == ImageChannel::Alpha && layer.getDataFormat()->getComponents() == 3) {
            channel = ImageChannel::One;
        }
        result[i] = static_cast<uint32_t>(channel);
    }
    return result;
}

namespace {

void invert(ShaderSource& shader, const Layer& input, Layer& output) {
    checkSampleFormat(*input.getDataFormat());
    if (input.getLayerType() != LayerType::Color) throw Exception("Expected a color layer");
    const auto& src = *input.getRepresentation<LayerWebGPU>();
    auto& dst = *output.getEditableRepresentation<LayerWebGPU>();
    const std::array textures{&src.resource()};
    render({dst}, {.label = shader.label(), .shader = shader.source(), .textures = textures});
}

uint32_t volumeChannel(const Volume& volume, int channel) {
    checkSampleFormat(*volume.getDataFormat());
    if (static_cast<size_t>(channel) >= volume.getDataFormat()->getComponents()) {
        throw Exception("Selected channel is missing from WebGPU volume");
    }
    const auto selected = volume.getSwizzleMask()[channel];
    if (selected == ImageChannel::Alpha && volume.getDataFormat()->getComponents() == 3) {
        return static_cast<uint32_t>(ImageChannel::One);
    }
    return static_cast<uint32_t>(selected);
}

vec4 samplingMap(const Volume& volume, size2_t viewport) {
    const auto range = volume.dataMap.dataRange;
    const auto scale =
        volume.getDataFormat()->getNumericType() == NumericType::UnsignedInteger ? 255.0 : 1.0;
    const double inv = range.x == range.y ? 0.0 : 1.0 / (range.y - range.x);
    return {vec2{viewport}, static_cast<float>(scale * inv), static_cast<float>(-range.x * inv)};
}

}  // namespace

std::function<ProcessorStatus()> renderReady(InviwoApplication* app,
                                             std::function<ProcessorStatus()> inputs) {
    return [app, inputs = std::move(inputs)]() -> ProcessorStatus {
        const auto* caps = app->getCapabilitiesByType<WebGPUCapabilities>();
        if (!caps || caps->info().status != Status::Ready) {
            return {ProcessorStatus::Error, "WebGPU device unavailable"};
        }
        return inputs();
    };
}

RenderProcessor::RenderProcessor(InviwoApplication* app) {
    isReady_.setUpdate(renderReady(app, getDefaultIsReadyUpdater(this)));
}

const ProcessorInfo RedGreenProcessor::processorInfo_{"org.inviwo.webgpu.RedGreenProcessor",
                                                      "Red Green Processor (WebGPU)", "Various",
                                                      CodeState::Experimental, Tag{"WebGPU"}};
const ProcessorInfo& RedGreenProcessor::getProcessorInfo() const { return processorInfo_; }

const ProcessorInfo FirstIVWProcessor::processorInfo_{"org.inviwo.webgpu.FirstIVWProcessor",
                                                      "First Processor (WebGPU)", "Various",
                                                      CodeState::Experimental, Tag{"WebGPU"}};
const ProcessorInfo& FirstIVWProcessor::getProcessorInfo() const { return processorInfo_; }

const ProcessorInfo LayerInvert::processorInfo_{"org.inviwo.webgpu.LayerInvert",
                                                "Layer Invert (WebGPU)", "Layer Operation",
                                                CodeState::Experimental, Tag{"WebGPU"}};
const ProcessorInfo& LayerInvert::getProcessorInfo() const { return processorInfo_; }

const ProcessorInfo ImageInvert::processorInfo_{"org.inviwo.webgpu.ImageInvert",
                                                "Image Invert (WebGPU)", "Image Operation",
                                                CodeState::Experimental, Tag{"WebGPU"}};
const ProcessorInfo& ImageInvert::getProcessorInfo() const { return processorInfo_; }

const ProcessorInfo Background::processorInfo_{"org.inviwo.webgpu.Background",
                                               "Background (WebGPU)", "Image Operation",
                                               CodeState::Experimental, Tag{"WebGPU"}};
const ProcessorInfo& Background::getProcessorInfo() const { return processorInfo_; }

const ProcessorInfo VolumeSlice::processorInfo_{
    "org.inviwo.webgpu.VolumeSlice",
    "Volume Slice (WebGPU)",
    "Volume Rendering",
    CodeState::Experimental,
    Tag{"WebGPU"},
    "Display an axis-aligned slice. Scroll to step through the volume. Enable picking "
    "to select a voxel with the left mouse button or drag the crosshair. Apply a transfer "
    "function to the selected channel or inspect the stored values with Sampling Query."_help};
const ProcessorInfo& VolumeSlice::getProcessorInfo() const { return processorInfo_; }

const ProcessorInfo AnalyticVolumeRaycaster::processorInfo_{
    "org.inviwo.webgpu.AnalyticVolumeRaycaster", "Analytic Volume Raycaster (WebGPU)",
    "Volume Rendering", CodeState::Experimental, Tag{"WebGPU"}};
const ProcessorInfo& AnalyticVolumeRaycaster::getProcessorInfo() const { return processorInfo_; }

RedGreenProcessor::RedGreenProcessor(InviwoApplication* app) : RenderProcessor{app} {
    addPorts(red_, green_);
}

void RedGreenProcessor::process() {
    clearImage(*red_.getEditableData()->getEditableRepresentation<ImageWebGPU>(), {1, 0, 0, 1});
    clearImage(*green_.getEditableData()->getEditableRepresentation<ImageWebGPU>(), {0, 1, 0, 1});
}

FirstIVWProcessor::FirstIVWProcessor(InviwoApplication* app)
    : RenderProcessor{app}
    , shader_{app, *this, "color.wgsl"}
    , quad_{util::makeBuffer<vec2>({{-1, -1}, {1, -1}, {-1, 1}, {1, 1}})}
    , triangle_{util::makeBuffer<vec2>({{0, 1}, {-1, -1}, {1, -1}})} {
    addPort(outport_);
    addProperty(color_);
}

void FirstIVWProcessor::process() {
    auto* image = outport_.getEditableData()->getEditableRepresentation<ImageWebGPU>();
    clearImage(*image, vec4{0});
    auto& dst = image->editableLayer(LayerType::Color);
    const auto draw = [&](const Buffer<vec2>& vertices, Topology topology, vec4 color) {
        const std::array attributes{Attribute{vertices.getRepresentation<BufferWebGPU>(), 0}};
        render({dst}, {.label = shader_.label(),
                       .shader = shader_.source(),
                       .uniforms = uniforms(color),
                       .attributes = attributes,
                       .topology = topology,
                       .clear = false});
    };
    draw(*quad_, Topology::TriangleStrip, vec4{color_.get(), 1.0f});
    draw(*triangle_, Topology::Triangles, {0, 1, 0, 1});
}

LayerInvert::LayerInvert(InviwoApplication* app)
    : RenderProcessor{app}, shader_{app, *this, "invert.wgsl"} {
    addPorts(inport_, outport_);
    addProperty(enabled_);
}

void LayerInvert::process() {
    const auto input = inport_.getData();
    if (!enabled_) {
        outport_.setData(input);
        return;
    }
    auto result = std::make_shared<Layer>(*input, noData);
    result->copyMetaDataFrom(*input);
    invert(shader_, *input, *result);
    outport_.setData(result);
}

ImageInvert::ImageInvert(InviwoApplication* app)
    : RenderProcessor{app}, shader_{app, *this, "invert.wgsl"} {
    addPorts(inport_, outport_);
}

void ImageInvert::process() {
    const auto input = inport_.getData();
    auto result = filteredImage(*input, input->getDataFormat());
    invert(shader_, *input->getColorLayer(), *result->getColorLayer());
    outport_.setData(result);
}

Background::Background(InviwoApplication* app)
    : RenderProcessor{app}
    , style_{"backgroundStyle",
             "Style",
             {{"linearGradientVertical", "Linear gradient (Vertical)", 0},
              {"linearGradientHorizontal", "Linear gradient (Horizontal)", 1},
              {"linearGradientSpherical", "Linear gradient (Spherical)", 2},
              {"uniformColor", "Uniform color", 3},
              {"checkerBoard", "Checkerboard", 4}},
             3}
    , color1_{"bgColor1", "Color 1", util::ordinalColor(1.0f, 1.0f, 1.0f, 1.0f)}
    , color2_{"bgColor2", "Color 2", util::ordinalColor(0.0f, 0.0f, 0.0f, 1.0f)}
    , checkerSize_{"checkerBoardSize", "Checkerboard Size", ivec2{10}, ivec2{1}, ivec2{256}}
    , blend_{"blendMode",
             "Blend mode",
             {{"backtofront", "Back To Front (Pre-multiplied)", 0},
              {"alphamixing", "Alpha Compositing", 1}}}
    , shader_{app, *this, "background.wgsl"}
    , transparent_{std::make_shared<Layer>(size2_t{1, 1}, DataVec4UInt8::get())} {
    inport_.setOptional(true);
    addPorts(inport_, outport_);
    addProperties(style_, color1_, color2_, checkerSize_, switchColors_, blend_);
    switchColors_.onChange([this]() {
        const auto color = color1_.get();
        color1_.set(color2_.get());
        color2_.set(color);
    });
}

void Background::process() {
    const auto image = inport_.hasData() ? inport_.getData() : nullptr;
    if (image) checkSampleFormat(*image->getDataFormat());
    auto result =
        image
            ? filteredImage(*image, DataFormatBase::get(image->getDataFormat()->getNumericType(), 4,
                                                        image->getDataFormat()->getPrecision()))
            : std::make_shared<Image>(outport_.getDimensions());
    result->getColorLayer()->setSwizzleMask(swizzlemasks::rgba);
    auto& dst = *result->getEditableRepresentation<ImageWebGPU>();
    if (!image) clearImage(dst, vec4{0});
    const auto* source = image ? image->getColorLayer() : transparent_.get();
    const auto& input = *source->getRepresentation<LayerWebGPU>();
    const std::array textures{&input.resource()};
    struct alignas(16) Params {
        vec4 color1;
        vec4 color2;
        vec2 viewport;
        uvec2 cell;
        uvec4 options;
        uvec4 channels;
    };
    static_assert(sizeof(Params) == 80);
    const Params params{color1_.get(),
                        color2_.get(),
                        vec2{result->getDimensions()},
                        uvec2{checkerSize_.get()},
                        uvec4{style_.get(), blend_.get(), image ? 1 : 0, 0},
                        sampleChannels(*source)};
    render({dst.editableLayer(LayerType::Color)}, {.label = shader_.label(),
                                                   .shader = shader_.source(),
                                                   .uniforms = uniforms(params),
                                                   .textures = textures});
    outport_.setData(result);
}

VolumeSlice::VolumeSlice(InviwoApplication* app)
    : RenderProcessor{app}
    , axis_{"sliceAxis",
            "Slice along axis",
            {{"x", "y-z plane", 0}, {"y", "z-x plane", 1}, {"z", "x-y plane", 2}}}
    , rotation_{"rotation",
                "Rotation (ccw)",
                {{"0", "0 deg", 0},
                 {"90", "90 deg", 1},
                 {"180", "180 deg", 2},
                 {"270", "270 deg", 3}}}
    , indicatorColor_{"indicatorColor", "Indicator Color",
                      util::ordinalColor(vec4{1.0f, 0.8f, 0.1f, 0.8f})}
    , tfGroup_{"tfGroup", "Transfer Function Properties",
               "Map the selected channel through the transfer function using the volume data "
               "range. Alpha Offset increases opacity after mapping."_help,
               false}
    , transfer_{"transferFunction", "Transfer Function",
                TransferFunction{
                    {{.pos = 0.0, .color = {0, 0, 0, 1}}, {.pos = 1.0, .color = {1, 1, 1, 1}}}},
                volumeTFData(volume_)}
    , sampleQuery_{"sampleQuery", "Sampling Query",
                   "Inspect the voxel under the mouse or the selected voxel when picking is "
                   "enabled. "
                   "Each new sample reads one texel from the GPU."_help,
                   false, InvalidationLevel::InvalidOutput}
    , samplePosition_{"samplePosition", "Voxel Position",
                      util::ordinalCount(ivec3{0})
                          .set(ReadOnly::Yes)
                          .set(InvalidationLevel::Valid)
                          .set(PropertySemantics::Text)
                          .set("One-based X, Y and Z indices. Zeros indicate no sample."_help)}
    , normalizedSample_{"normalizedSample", "Normalized Output",
                        util::ordinalSymmetricVector(vec4{0})
                            .set(ReadOnly::Yes)
                            .set(InvalidationLevel::Valid)
                            .set(PropertySemantics::Text)
                            .setInc(vec4{0.001f})
                            .set("Storage channels normalized by their data type. Floating-point "
                                 "values are unchanged."_help)}
    , volumeSample_{"volumeSample", "Sample Output",
                    util::ordinalSymmetricVector(vec4{0})
                        .set(ReadOnly::Yes)
                        .set(InvalidationLevel::Valid)
                        .set(PropertySemantics::Text)
                        .setInc(vec4{0.001f})
                        .set("Raw storage channels before swizzling or display mapping."_help)}
    , wheel_{"mouseShiftSlice", "Mouse Slice Shift",
             [this](Event* event) {
                 if (!handleEvents_ || !volume_.hasData()) return;
                 const auto delta = event->getAs<WheelEvent>()->delta().y;
                 if (!std::isfinite(delta) || delta == 0.0) return;
                 // A high-resolution trackpad can send several fractions of a step.
                 double steps;
                 scroll_ = std::modf(scroll_ + delta, &steps);
                 auto& slice = *std::array{&sliceX_, &sliceY_, &sliceZ_}[axis_.get()];
                 slice.set(static_cast<int>(
                     std::clamp(slice.get() + steps, 1.0, double(slice.getMaxValue()))));
                 event->markAsUsed();
             },
             std::make_unique<WheelEventMatcher>()}
    , marker_{"mouseSetMarker", "Mouse Set Marker", [this](Event* event) { setMarker(event); },
              MouseButton::Left, MouseState::Press | MouseState::Move}
    , tracker_{"mousePositionTracker", "Mouse Position Tracker",
               [this](Event* event) { trackPosition(event); }, MouseButton::None, MouseState::Move}
    , shader_{app, *this, "slice.wgsl"} {
    addPorts(volume_, outport_);
    transform_.addProperties(rotation_, flipHorizontal_, flipVertical_);
    selection_.addProperties(posPicking_, showIndicator_, indicatorColor_, indicatorSize_);
    tfGroup_.addProperties(transfer_, alphaOffset_);
    sampleQuery_.addProperties(samplePosition_, normalizedSample_, volumeSample_);
    samplePosition_.setSerializationMode(PropertySerializationMode::None);
    normalizedSample_.setSerializationMode(PropertySerializationMode::None);
    volumeSample_.setSerializationMode(PropertySerializationMode::None);
    wheel_.setVisible(false);
    wheel_.setCurrentStateAsDefault();
    tracker_.setVisible(false);
    tracker_.setCurrentStateAsDefault();
    addProperties(axis_, sliceX_, sliceY_, sliceZ_, channel_, transform_, selection_, tfGroup_,
                  sampleQuery_, handleEvents_, wheel_, marker_, tracker_);
    const auto updateIndicator = [this]() {
        showIndicator_.setReadOnly(!posPicking_);
        indicatorColor_.setReadOnly(!posPicking_ || !showIndicator_);
        indicatorSize_.setReadOnly(!posPicking_ || !showIndicator_);
    };
    posPicking_.onChange(updateIndicator);
    showIndicator_.onChange(updateIndicator);
    updateIndicator();
    posPicking_.onChange([this]() { clearSample(); });
    sampleQuery_.getBoolProperty()->onChange([this]() { clearSample(); });
    axis_.onChange([this]() { scroll_ = 0.0; });
    handleEvents_.onChange([this]() {
        scroll_ = 0.0;
        if (!posPicking_) clearSample();
    });
    volume_.onDisconnect([this]() { clearSample(); });
    volume_.onChange([this]() {
        scroll_ = 0.0;
        // A new time step can reuse both the volume allocation and the voxel index.
        sampledVoxel_.reset();
        if (!volume_.hasData()) return;
        const auto dims = volume_.getData()->getDimensions();
        const std::array slices{&sliceX_, &sliceY_, &sliceZ_};
        for (size_t i = 0; i < 3; ++i) {
            // Keep the selected slice on workspace reload and on same-sized time steps.
            if (slices[i]->getMaxValue() == static_cast<int>(dims[i])) continue;
            slices[i]->setMaxValue(static_cast<int>(dims[i]));
            slices[i]->set(static_cast<int>((dims[i] + 1) / 2));
        }
    });
}

VolumeSlice::View VolumeSlice::view() const {
    // Each screen axis selects one volume axis and a direction. A counterclockwise
    // quarter turn maps screen X to -V and screen Y to U. Flip in screen space last.
    const auto axis = axis_.get();
    uvec2 axes{(axis + 1) % 3, (axis + 2) % 3};
    const auto turns = rotation_.get();
    if (turns % 2) std::swap(axes.x, axes.y);
    return {
        axes,
        {flipHorizontal_.get() != (turns == 1 || turns == 2), flipVertical_.get() != (turns >= 2)}};
}

uvec3 VolumeSlice::selectedVoxel(uvec3 dims) const {
    return glm::min(uvec3{sliceX_.get(), sliceY_.get(), sliceZ_.get()}, dims) - 1u;
}

uvec3 VolumeSlice::voxelAt(dvec2 position, uvec2 size, uvec3 dims) const {
    auto voxel = selectedVoxel(dims);
    const auto [axes, reversed] = view();
    for (size_t i = 0; i < 2; ++i) {
        // Match the fragment's pixel center, including ties on voxel boundaries.
        const auto last = size[i] - 1;
        auto pixel = static_cast<size_t>(std::round(std::clamp(position[i], 0.0, 1.0) * last));
        if (reversed[i]) pixel = last - pixel;
        voxel[axes[i]] = static_cast<uint32_t>((2 * pixel + 1) * dims[axes[i]] / (2uz * size[i]));
    }
    return voxel;
}

void VolumeSlice::setMarker(Event* event) {
    if (!handleEvents_ || !posPicking_ || !volume_.hasData()) return;
    const auto* mouse = event->getAs<MouseEvent>();
    const auto size = mouse->canvasSize();
    const auto pos = mouse->posNormalized();
    if (!size.x || !size.y || !std::isfinite(pos.x) || !std::isfinite(pos.y)) return;
    const auto voxel = voxelAt(pos, size, volume_.getData()->getDimensions());
    const std::array slices{&sliceX_, &sliceY_, &sliceZ_};
    const NetworkLock lock{this};
    for (int i = 0; i < 3; ++i) {
        if (i != axis_.get()) slices[i]->set(static_cast<int>(voxel[i] + 1));
    }
    event->markAsUsed();
}

void VolumeSlice::trackPosition(Event* event) {
    if (!handleEvents_ || !sampleQuery_ || posPicking_ || !volume_.isReady()) return;
    const auto* mouse = event->getAs<MouseEvent>();
    const auto size = mouse->canvasSize();
    const auto pos = mouse->posNormalized();
    if (!size.x || !size.y || !(pos.x >= 0.0 && pos.x <= 1.0 && pos.y >= 0.0 && pos.y <= 1.0)) {
        clearSample();
        return;
    }
    hoverPosition_ = pos;
    const auto& field = *volume_.getData()->getRepresentation<VolumeWebGPU>();
    updateSample(field, voxelAt(pos, size, field.getDimensions()));
    event->markAsUsed();
}

void VolumeSlice::updateSample(const VolumeWebGPU& field, uvec3 voxel) {
    if (sampledVoxel_ == voxel) return;
    const auto sample = field.readVoxel(voxel);
    const NetworkLock lock{this};
    sampledVoxel_ = voxel;
    samplePosition_.set(ivec3{voxel} + 1);
    volumeSample_.set(sample.value);
    normalizedSample_.set(sample.normalized);
}

void VolumeSlice::clearSample() {
    hoverPosition_.reset();
    sampledVoxel_.reset();
    const NetworkLock lock{this};
    samplePosition_.set(ivec3{0});
    normalizedSample_.set(vec4{0});
    volumeSample_.set(vec4{0});
}

void VolumeSlice::process() {
    const auto input = volume_.getData();
    const auto& field = *input->getRepresentation<VolumeWebGPU>();
    const auto orientation = view();
    const auto dims = uvec3{input->getDimensions()};
    const auto voxel = selectedVoxel(dims);
    const auto channel = volumeChannel(*input, channel_.get());
    const auto size = outport_.getDimensions();
    // Issue the query before the slice draws to keep those draws out of the wait.
    if (sampleQuery_) {
        if (posPicking_) {
            updateSample(field, voxel);
        } else if (hoverPosition_) {
            updateSample(field, voxelAt(*hoverPosition_, size, dims));
        }
    }
    auto image = std::make_shared<Image>(size);
    auto& dst = *image->getEditableRepresentation<ImageWebGPU>();
    clearImage(dst, vec4{0});
    vec2 center{};
    for (size_t i = 0; i < 2; ++i) {
        const auto axis = orientation.axes[i];
        const auto index = orientation.reversed[i] ? dims[axis] - 1 - voxel[axis] : voxel[axis];
        center[i] = (index + 0.5f) * size[i] / dims[axis];
    }
    struct alignas(16) Params {
        vec4 map;
        View view;
        uvec4 voxel;
        vec2 center;
        float radius;
        float alphaOffset;
        vec4 color;
    };
    static_assert(sizeof(Params) == 80);
    const Params params{samplingMap(*input, size),
                        orientation,
                        uvec4{voxel, channel},
                        center,
                        indicatorSize_.get(),
                        alphaOffset_.get(),
                        posPicking_ && showIndicator_ ? indicatorColor_.get() : vec4{0}};
    // The grayscale entry point only binds the volume, so it never uploads a lookup table.
    const auto* lut = tfGroup_ ? transfer_.getRepresentation<LayerWebGPU>() : nullptr;
    const std::array textures{&field.resource(), lut ? &lut->resource() : nullptr};
    render({dst.editableLayer(LayerType::Color)},
           {.label = shader_.label(),
            .shader = shader_.source(),
            .uniforms = uniforms(params),
            .textures = std::span{textures}.first(lut ? 2 : 1),
            .fragmentEntry = lut ? "mapped" : "fragment"});
    outport_.setData(image);
}

RaycasterBase::RaycasterBase(InviwoApplication* app, std::string_view raySource)
    : RenderProcessor{app}
    , camera_{"camera", "Camera", util::boundingBox(volume_)}
    , trackball_{&camera_}
    , transfer_{"transferFunction", "Transfer Function", volumeTFData(volume_)}
    , rays_{app, *this, raySource}
    , shader_{app, *this, "raycasting.wgsl"} {
    addPort(volume_, "VolumePortGroup");
    addPort(outport_, "ImagePortGroup1");
    addProperties(channel_, transfer_, sampling_, camera_, trackball_);
}

AnalyticVolumeRaycaster::AnalyticVolumeRaycaster(InviwoApplication* app)
    : RaycasterBase{app, "analytic.wgsl"} {}

void AnalyticVolumeRaycaster::process() { cast(nullptr, nullptr); }

const ProcessorInfo VolumeRaycaster::processorInfo_{"org.inviwo.webgpu.VolumeRaycaster",
                                                    "Volume Raycaster (WebGPU)", "Volume Rendering",
                                                    CodeState::Experimental, Tag{"WebGPU"}};
const ProcessorInfo& VolumeRaycaster::getProcessorInfo() const { return processorInfo_; }

VolumeRaycaster::VolumeRaycaster(InviwoApplication* app) : RaycasterBase{app, "proxy.wgsl"} {
    addPort(entry_, "ImagePortGroup1");
    addPort(exit_, "ImagePortGroup1");
}

void VolumeRaycaster::process() {
    const auto entry = entry_.getData();
    const auto exit = exit_.getData();
    if (!entry || !exit) throw Exception("Missing WebGPU entry or exit points");
    cast(entry.get(), exit.get());
}

void RaycasterBase::cast(const Image* entry, const Image* exit) {
    const auto input = volume_.getData();
    const auto& field = *input->getRepresentation<VolumeWebGPU>();
    auto image = std::make_shared<Image>(outport_.getDimensions());
    auto& dst = *image->getEditableRepresentation<ImageWebGPU>();
    const auto& lut = *transfer_.getRepresentation<LayerWebGPU>();
    const auto& coordinates = input->getCoordinateTransformer();
    const auto clipToTexture = coordinates.getWorldToTextureMatrix() * camera_.inverseViewMatrix() *
                               camera_.inverseProjectionMatrix();
    const auto textureToClip =
        camera_.projectionMatrix() * camera_.viewMatrix() * coordinates.getTextureToWorldMatrix();
    struct alignas(16) Params {
        mat4 clipToTexture;
        mat4 textureToClip;
        vec4 map;
        float rate;
        uint32_t channel;
        uint32_t linear;
        uint32_t padding;
    };
    static_assert(sizeof(Params) == 160);
    const Params params{mat4{clipToTexture},
                        mat4{textureToClip},
                        samplingMap(*input, image->getDimensions()),
                        sampling_.get(),
                        volumeChannel(*input, channel_.get()),
                        input->getInterpolation() == InterpolationType::Linear ? 1u : 0u,
                        0};
    std::vector<const Allocation*> textures{&field.resource(), &lut.resource()};
    if (entry && exit) {
        for (const auto* points : {entry, exit}) {
            if (points->getDimensions() != image->getDimensions() ||
                points->getDataFormat() != DataVec4Float32::get()) {
                throw Exception("WebGPU ray endpoints require matching RGBA Float32 images");
            }
            textures.push_back(
                &points->getColorLayer()->getRepresentation<LayerWebGPU>()->resource());
        }
    }
    const auto source = std::string{shader_.source()} + "\n" + std::string{rays_.source()};
    const auto label = std::string{shader_.label()} + " + " + std::string{rays_.label()};
    render({dst.editableLayer(LayerType::Color), &dst.editableLayer(LayerType::Depth)},
           {.label = label, .shader = source, .uniforms = uniforms(params), .textures = textures});
    outport_.setData(image);
}

}  // namespace inviwo::webgpu
