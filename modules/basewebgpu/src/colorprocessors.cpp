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

#include <inviwo/basewebgpu/processors/colorprocessors.h>
#include "renderutils.h"

#include <inviwo/webgpu/image/layerwebgpu.h>
#include <inviwo/core/datastructures/image/layer.h>
#include <inviwo/core/util/exception.h>

#include <algorithm>
#include <array>
#include <optional>
#include <vector>

namespace inviwo::webgpu {

namespace {

const std::vector<OptionPropertyIntOption> channels{
    {"r", "Red", 0}, {"g", "Green", 1}, {"b", "Blue", 2}, {"a", "Alpha", 3}};

const std::vector<OptionPropertyIntOption> luminance{
    {"perceived", "Perceived", 0}, {"relative", "Relative", 1}, {"average", "Average", 2},
    {"red", "Red only", 3},        {"green", "Green only", 4},  {"blue", "Blue only", 5}};
constexpr std::array weights{vec3{0.299f, 0.587f, 0.114f},
                             vec3{0.2126f, 0.7152f, 0.0722f},
                             vec3{1.0f / 3.0f},
                             vec3{1, 0, 0},
                             vec3{0, 1, 0},
                             vec3{0, 0, 1}};

const std::vector<OptionPropertyStringOption> comparisons{{"greater", "Greater", ">"},
                                                          {"greaterEqual", "Greater Equal", ">="},
                                                          {"less", "Less", "<"},
                                                          {"lessEqual", "Less Equal", "<="}};

}  // namespace

// Both port types use the same WGSL and property semantics. Only construct
// the properties for the selected processor, including its optional lookup.
class ColorTransform {
public:
    ColorTransform(InviwoApplication* app, RenderProcessor& owner, ColorOperation operation)
        : operation_{operation}, shader_{app, owner, "filter.wgsl"} {
        using enum ColorOperation;
        switch (operation_) {
            case Gamma:
                owner.addProperty(
                    gamma_.emplace("gammaFactor", "Gamma Correction", 1.0f, 0.0f, 2.0f, 0.01f));
                break;
            case Grayscale:
                owner.addProperty(model_.emplace("luminanceModel", "Luminance Model", luminance));
                break;
            case Select: owner.addProperty(channel_.emplace("channel", "Channel", channels)); break;
            case Binary:
            case Mapping:
                owner.addProperty(
                    channel_.emplace("channel", "Channel", util::enumeratedOptions("Channel", 4)));
                if (operation_ == Binary) {
                    owner.addProperty(threshold_.emplace("threshold", "Threshold",
                                                         util::ordinalSymmetricVector(0.5f, 1.0f)));
                    owner.addProperty(comparison_.emplace("comparison", "Comparison", comparisons));
                } else {
                    owner.addProperty(transfer_.emplace("transferFunction", "Transfer Function"));
                    transfer_->onChange([this]() { lookup_.reset(); });
                }
                break;
        }
    }

    const DataFormatBase* outputFormat(const Layer& input, bool image) const {
        if (input.getLayerType() != LayerType::Color) throw Exception("Expected a color layer");
        const auto* format = input.getDataFormat();
        checkSampleFormat(*format);
        using enum ColorOperation;
        if (operation_ == Binary && image) return DataUInt8::get();
        if (operation_ == Grayscale || operation_ == Gamma) return format;
        const size_t components = operation_ == Mapping ? 4 : 1;
        return DataFormatBase::get(format->getNumericType(), components, format->getPrecision());
    }

    void apply(const Layer& input, Layer& output, bool image) {
        using enum ColorOperation;
        if (operation_ == Mapping) output.setSwizzleMask(swizzlemasks::rgba);
        if (operation_ == Select) output.setSwizzleMask(swizzlemasks::luminance);
        if (operation_ == Binary) {
            output.setSwizzleMask(image ? swizzlemasks::defaultColor(1)
                                        : swizzlemasks::defaultData(1));
        }
        if (operation_ == Mapping || operation_ == Binary) {
            output.dataMap.dataRange = DataMapper::defaultDataRangeFor(output.getDataFormat());
            output.dataMap.valueRange = {0, 1};
        }
        const auto& src = input.getRepresentation<LayerWebGPU>()->resource();
        auto& dst = *output.getEditableRepresentation<LayerWebGPU>();
        // Alias the sampled input at the unused LUT slot for non-mapping operations.
        const Allocation* lut = &src;
        if (transfer_) {
            if (!lookup_) lookup_ = makeLookup(transfer_->get());
            lut = &lookup_->getRepresentation<LayerWebGPU>()->resource();
        }
        const std::array textures{&src, lut};
        const auto range = input.dataMap.dataRange;
        const double inv = range.x == range.y ? 0.0 : 1.0 / (range.y - range.x);
        const double raw =
            input.getDataFormat()->getNumericType() == NumericType::UnsignedInteger ? 255.0 : 1.0;
        struct alignas(16) Params {
            uvec4 channels;
            uvec4 options;
            vec4 weightExponent;
            vec4 thresholdMap;
        };
        static_assert(sizeof(Params) == 64);
        const Params params{
            sampleChannels(input),
            uvec4{static_cast<uint32_t>(operation_), channel_ ? channel_->get() : 0,
                  comparison_ ? comparison_->getSelectedIndex() : 0, 0},
            vec4{model_ ? weights[model_->get()] : vec3{0}, gamma_ ? gamma_->get() : 1.0f},
            vec4{threshold_ ? threshold_->get() : 0.0f, static_cast<float>(raw * inv),
                 static_cast<float>(-range.x * inv), 0}};
        render({dst}, {.label = shader_.label(),
                       .shader = shader_.source(),
                       .uniforms = uniforms(params),
                       .textures = textures});
    }

private:
    ColorOperation operation_;
    ShaderSource shader_;
    std::optional<OptionPropertyInt> model_;
    std::optional<FloatProperty> gamma_;
    std::optional<OptionPropertyInt> channel_;
    std::optional<FloatProperty> threshold_;
    std::optional<OptionPropertyString> comparison_;
    std::optional<TransferFunctionProperty> transfer_;
    std::shared_ptr<Layer> lookup_;
};

ImageFilter::ImageFilter(InviwoApplication* app, ColorOperation operation) : RenderProcessor{app} {
    addPorts(inport_, outport_);
    transform_ = std::make_unique<ColorTransform>(app, *this, operation);
}
ImageFilter::~ImageFilter() = default;
void ImageFilter::process() {
    const auto input = inport_.getData();
    const auto& color = *input->getColorLayer();
    auto result = filteredImage(*input, transform_->outputFormat(color, true));
    transform_->apply(color, *result->getColorLayer(), true);
    outport_.setData(result);
}

LayerFilter::LayerFilter(InviwoApplication* app, ColorOperation operation) : RenderProcessor{app} {
    addPorts(inport_, outport_);
    addProperty(enabled_);
    transform_ = std::make_unique<ColorTransform>(app, *this, operation);
}
LayerFilter::~LayerFilter() = default;
void LayerFilter::process() {
    const auto input = inport_.getData();
    if (!enabled_) {
        outport_.setData(input);
        return;
    }
    const auto* format = transform_->outputFormat(*input, false);
    auto result = std::make_shared<Layer>(*input, noData, LayerConfig{.formatId = format->getId()});
    result->copyMetaDataFrom(*input);
    transform_->apply(*input, *result, false);
    outport_.setData(result);
}

const ProcessorInfo ImageGrayscale::processorInfo_{"org.inviwo.webgpu.ImageGrayscale",
                                                   "Image Grayscale (WebGPU)", "Image Operation",
                                                   CodeState::Experimental, Tag{"WebGPU"}};
const ProcessorInfo& ImageGrayscale::getProcessorInfo() const { return processorInfo_; }
ImageGrayscale::ImageGrayscale(InviwoApplication* app)
    : ImageFilter{app, ColorOperation::Grayscale} {}

const ProcessorInfo LayerGrayscale::processorInfo_{"org.inviwo.webgpu.LayerGrayscale",
                                                   "Layer Grayscale (WebGPU)", "Layer Operation",
                                                   CodeState::Experimental, Tag{"WebGPU"}};
const ProcessorInfo& LayerGrayscale::getProcessorInfo() const { return processorInfo_; }
LayerGrayscale::LayerGrayscale(InviwoApplication* app)
    : LayerFilter{app, ColorOperation::Grayscale} {}

const ProcessorInfo ImageGamma::processorInfo_{"org.inviwo.webgpu.ImageGamma",
                                               "Image Gamma (WebGPU)", "Image Operation",
                                               CodeState::Experimental, Tag{"WebGPU"}};
const ProcessorInfo& ImageGamma::getProcessorInfo() const { return processorInfo_; }
ImageGamma::ImageGamma(InviwoApplication* app) : ImageFilter{app, ColorOperation::Gamma} {}

const ProcessorInfo ImageBinary::processorInfo_{"org.inviwo.webgpu.ImageBinary",
                                                "Image Binary (WebGPU)", "Image Operation",
                                                CodeState::Experimental, Tag{"WebGPU"}};
const ProcessorInfo& ImageBinary::getProcessorInfo() const { return processorInfo_; }
ImageBinary::ImageBinary(InviwoApplication* app) : ImageFilter{app, ColorOperation::Binary} {}

const ProcessorInfo LayerBinary::processorInfo_{"org.inviwo.webgpu.LayerBinary",
                                                "Layer Binary (WebGPU)", "Layer Operation",
                                                CodeState::Experimental, Tag{"WebGPU"}};
const ProcessorInfo& LayerBinary::getProcessorInfo() const { return processorInfo_; }
LayerBinary::LayerBinary(InviwoApplication* app) : LayerFilter{app, ColorOperation::Binary} {}

const ProcessorInfo ImageColorMapping::processorInfo_{
    "org.inviwo.webgpu.ImageColorMapping", "Image Color Mapping (WebGPU)", "Image Operation",
    CodeState::Experimental, Tag{"WebGPU"}};
const ProcessorInfo& ImageColorMapping::getProcessorInfo() const { return processorInfo_; }
ImageColorMapping::ImageColorMapping(InviwoApplication* app)
    : ImageFilter{app, ColorOperation::Mapping} {}

const ProcessorInfo LayerColorMapping::processorInfo_{
    "org.inviwo.webgpu.LayerColorMapping", "Layer Color Mapping (WebGPU)", "Layer Operation",
    CodeState::Experimental, Tag{"WebGPU"}};
const ProcessorInfo& LayerColorMapping::getProcessorInfo() const { return processorInfo_; }
LayerColorMapping::LayerColorMapping(InviwoApplication* app)
    : LayerFilter{app, ColorOperation::Mapping} {}

const ProcessorInfo ImageChannelSelect::processorInfo_{
    "org.inviwo.webgpu.ImageChannelSelect", "Image Channel Select (WebGPU)", "Image Operation",
    CodeState::Experimental, Tag{"WebGPU"}};
const ProcessorInfo& ImageChannelSelect::getProcessorInfo() const { return processorInfo_; }
ImageChannelSelect::ImageChannelSelect(InviwoApplication* app)
    : ImageFilter{app, ColorOperation::Select} {}

const ProcessorInfo ImageChannelCombine::processorInfo_{
    "org.inviwo.webgpu.ImageChannelCombine", "Image Channel Combine (WebGPU)", "Image Operation",
    CodeState::Experimental, Tag{"WebGPU"}};
const ProcessorInfo& ImageChannelCombine::getProcessorInfo() const { return processorInfo_; }
ImageChannelCombine::ImageChannelCombine(InviwoApplication* app)
    : RenderProcessor{app}
    , ports_{ImageInport{"inport0", true}, ImageInport{"inport1", true},
             ImageInport{"inport2", true}, ImageInport{"inport3", true}}
    , channels_{OptionPropertyInt{"redChannel", "Red Channel", channels},
                OptionPropertyInt{"greenChannel", "Green Channel", channels},
                OptionPropertyInt{"blueChannel", "Blue Channel", channels},
                OptionPropertyInt{"alphaChannel", "Alpha Channel", channels}}
    , shader_{app, *this, "combine.wgsl"} {
    ports_[3].setOptional(true);
    for (auto& port : ports_) addPort(port);
    addPort(outport_);
    for (auto& channel : channels_) addProperty(channel);
    addProperty(alpha_);
}

void ImageChannelCombine::process() {
    const auto first = ports_[0].getData();
    std::array<const Allocation*, 4> inputs{};
    struct alignas(16) Params {
        uvec4 channels;
        float alpha;
        uint32_t useAlpha;
        uvec2 padding;
    };
    static_assert(sizeof(Params) == 32);
    Params params{{}, alpha_.get(), ports_[3].hasData() ? 1u : 0u, {}};
    bool floating = false;
    for (size_t i = 0; i < 4; ++i) {
        const auto source = ports_[i].hasData() ? ports_[i].getData() : first;
        if (source->getDimensions() != first->getDimensions()) {
            throw Exception("Image Channel Combine requires matching image dimensions");
        }
        const auto& layer = *source->getColorLayer();
        checkSampleFormat(*layer.getDataFormat());
        floating |= layer.getDataFormat()->getNumericType() == NumericType::Float;
        params.channels[i] = sampleChannels(layer)[channels_[i].get()];
        inputs[i] = &layer.getRepresentation<LayerWebGPU>()->resource();
    }
    const DataFormatBase* format = DataVec4UInt8::get();
    if (floating) format = DataVec4Float32::get();
    auto result = filteredImage(*first, format);
    auto* layer = result->getColorLayer();
    layer->setSwizzleMask(swizzlemasks::rgba);
    layer->dataMap.dataRange = DataMapper::defaultDataRangeFor(format);
    layer->dataMap.valueRange = {0, 1};
    render({*layer->getEditableRepresentation<LayerWebGPU>()}, {.label = shader_.label(),
                                                                .shader = shader_.source(),
                                                                .uniforms = uniforms(params),
                                                                .textures = inputs});
    outport_.setData(result);
}

const ProcessorInfo ImageLayer::processorInfo_{"org.inviwo.webgpu.ImageLayer",
                                               "Image Layer (WebGPU)", "Image Operation",
                                               CodeState::Experimental, Tag{"WebGPU"}};
const ProcessorInfo& ImageLayer::getProcessorInfo() const { return processorInfo_; }

const ProcessorInfo ImageCompositeProcessor::processorInfo_{
    "org.inviwo.webgpu.ImageCompositeProcessor", "Image Composite (WebGPU)", "Image Operation",
    CodeState::Experimental, Tag{"WebGPU"}};
const ProcessorInfo& ImageCompositeProcessor::getProcessorInfo() const { return processorInfo_; }

const ProcessorInfo ImageMixer::processorInfo_{"org.inviwo.webgpu.ImageMixer",
                                               "Image Mixer (WebGPU)", "Image Operation",
                                               CodeState::Experimental, Tag{"WebGPU"}};
const ProcessorInfo& ImageMixer::getProcessorInfo() const { return processorInfo_; }

ImageLayer::ImageLayer(InviwoApplication* app)
    : RenderProcessor{app}
    , selected_{"outputLayer",
                "Output Layer",
                {{"color0", "Color Layer 1", 0},
                 {"color1", "Color Layer 2", 1},
                 {"color2", "Color Layer 3", 2},
                 {"color3", "Color Layer 4", 3},
                 {"color4", "Color Layer 5", 4},
                 {"color5", "Color Layer 6", 5},
                 {"color6", "Color Layer 7", 6},
                 {"depth", "Depth Layer", -1},
                 {"picking", "Picking Layer", -2}}}
    , shader_{app, *this, "layer.wgsl"} {
    addPorts(input_, output_);
    addProperty(selected_);
}

void ImageLayer::process() {
    const auto src = input_.getData();
    const auto selected = selected_.get();
    const auto* layer = selected < 0 ? src->getPickingLayer() : src->getColorLayer(selected);
    if (!layer) throw Exception("Selected WebGPU image layer is missing");
    checkSampleFormat(*layer->getDataFormat());
    auto result = std::make_shared<Image>(src->getDimensions());
    result->copyMetaDataFrom(*src);
    const auto& group = *src->getRepresentation<ImageWebGPU>();
    const std::array textures{&layer->getRepresentation<LayerWebGPU>()->resource(),
                              &group.layer(LayerType::Depth).resource(),
                              &group.layer(LayerType::Picking).resource()};
    const std::array params{sampleChannels(*layer), uvec4{selected == -1 ? 1u : 0u, 0, 0, 0}};
    render(attachments(*result->getEditableRepresentation<ImageWebGPU>()),
           {.label = shader_.label(),
            .shader = shader_.source(),
            .uniforms = uniforms(params),
            .textures = textures});
    output_.setData(result);
}

namespace {

constexpr uint32_t compositeMode = 12;

std::shared_ptr<Image> mixImages(ShaderSource& shader, const Image& first, const Image& second,
                                 uint32_t mode, float weight, bool clamp) {
    if (first.getDimensions() != second.getDimensions()) {
        throw Exception("WebGPU compositing requires matching image dimensions");
    }
    const auto* a = first.getDataFormat();
    const auto* b = second.getDataFormat();
    checkSampleFormat(*a);
    checkSampleFormat(*b);
    const auto components = std::max(a->getComponents(), b->getComponents());
    const bool floating =
        a->getNumericType() == NumericType::Float || b->getNumericType() == NumericType::Float;
    const auto* format =
        DataFormatBase::get(floating ? NumericType::Float : NumericType::UnsignedInteger,
                            components, floating ? 32 : 8);
    auto result = std::make_shared<Image>(first.getDimensions(),
                                          mode == compositeMode ? DataVec4UInt8::get() : format);
    result->copyMetaDataFrom(first);
    const auto& lhs = *first.getRepresentation<ImageWebGPU>();
    const auto& rhs = *second.getRepresentation<ImageWebGPU>();
    const std::array textures{
        &lhs.layer(LayerType::Color).resource(),   &lhs.layer(LayerType::Depth).resource(),
        &lhs.layer(LayerType::Picking).resource(), &rhs.layer(LayerType::Color).resource(),
        &rhs.layer(LayerType::Depth).resource(),   &rhs.layer(LayerType::Picking).resource()};
    struct alignas(16) Params {
        uvec4 first;
        uvec4 second;
        uint32_t mode;
        float weight;
        uint32_t clamp;
        uint32_t padding;
    };
    static_assert(sizeof(Params) == 48);
    const Params params{sampleChannels(*first.getColorLayer()),
                        sampleChannels(*second.getColorLayer()),
                        mode,
                        weight,
                        clamp ? 1u : 0u,
                        0};
    render(attachments(*result->getEditableRepresentation<ImageWebGPU>()),
           {.label = shader.label(),
            .shader = shader.source(),
            .uniforms = uniforms(params),
            .textures = textures});
    return result;
}

}  // namespace

ImageCompositeProcessor::ImageCompositeProcessor(InviwoApplication* app)
    : RenderProcessor{app}, shader_{app, *this, "mix.wgsl"} {
    addPorts(first_, second_, output_);
}

void ImageCompositeProcessor::process() {
    output_.setData(
        mixImages(shader_, *first_.getData(), *second_.getData(), compositeMode, 0, false));
}

ImageMixer::ImageMixer(InviwoApplication* app)
    : RenderProcessor{app}
    , mode_{"blendMode",
            "Blend Mode",
            {{"mix", "Mix", 0},
             {"over", "Over", 1},
             {"multiply", "Multiply", 2},
             {"screen", "Screen", 3},
             {"overlay", "Overlay", 4},
             {"hardlight", "Hard Light", 5},
             {"divide", "Divide", 6},
             {"addition", "Addition", 7},
             {"subtraction", "Subtraction", 8},
             {"difference", "Difference", 9},
             {"darkenonly", "Darken Only (min)", 10},
             {"brightenonly", "Brighten Only (max)", 11}}}
    , shader_{app, *this, "mix.wgsl"} {
    addPorts(first_, second_, output_);
    addProperties(mode_, weight_, clamp_);
    mode_.onChange([this]() { weight_.setVisible(mode_.get() == 0); });
}

void ImageMixer::process() {
    output_.setData(mixImages(shader_, *first_.getData(), *second_.getData(),
                              static_cast<uint32_t>(mode_.get()), weight_.get(), clamp_.get()));
}

}  // namespace inviwo::webgpu
