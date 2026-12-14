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

#include <inviwo/basewebgpu/processors/normalization.h>
#include "renderutils.h"

#include <inviwo/webgpu/image/layerwebgpu.h>
#include <inviwo/core/datastructures/image/layer.h>
#include <inviwo/core/util/exception.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>

namespace inviwo::webgpu {

namespace {

auto boundsState() {
    return util::ordinalSymmetricVector(dvec4{0}, dvec4{100.0})
        .setInc(dvec4{0.0001})
        .set(PropertySemantics::Text)
        .set(InvalidationLevel::Valid);
}

}  // namespace

Normalization::Normalization(InviwoApplication* app, Input input)
    : RenderProcessor{app}
    , input_{input}
    , separate_{input == Input::Image ? "normalizeSeparately" : "normalizeIndividually",
                "Normalize Channels Separately", false}
    , range_{"range",
             "Manual Range",
             0.0,
             1.0,
             std::numeric_limits<float>::lowest(),
             std::numeric_limits<float>::max(),
             0.001,
             0.0,
             InvalidationLevel::InvalidOutput,
             PropertySemantics::Text}
    , dataMin_{"dataMin", "Min Value", boundsState()}
    , dataMax_{"dataMax", "Max Value", boundsState()}
    , shader_{app, *this, "normalize.wgsl"} {
    addProperties(separate_, signNormalized_, manual_, range_, dataMin_, dataMax_);
    dataMin_.setReadOnly(true);
    dataMax_.setReadOnly(true);
    range_.setVisible(false);
    manual_.onChange([this]() {
        range_.setVisible(manual_.get());
        separate_.setVisible(!manual_.get());
        dataMin_.setVisible(!manual_.get());
        dataMax_.setVisible(!manual_.get());
    });
}

void Normalization::normalize(const Layer& input, Layer& output, bool changed) {
    if (input.getLayerType() != LayerType::Color) throw Exception("Expected a color layer");
    const auto* format = input.getDataFormat();
    checkSampleFormat(*format);
    const auto& src = *input.getRepresentation<LayerWebGPU>();
    const bool preserveAlpha = input_ == Input::Image;
    const auto channels = std::min<size_t>(format->getComponents(), preserveAlpha ? 3 : 4);
    if (changed) ranges_.reset();

    ChannelRanges bounds{};
    if (manual_) {
        bounds.fill(range_.get());
    } else {
        if (!ranges_) {
            ranges_ = layerRanges(src);
            dvec4 low{0}, high{0};
            for (size_t c = 0; c < ranges_->size(); ++c) {
                if (const auto& range = (*ranges_)[c]) {
                    low[c] = range->x;
                    high[c] = range->y;
                }
            }
            dataMin_.set(low);
            dataMax_.set(high);
        }
        bounds = *ranges_;
        if (!separate_) {
            std::optional<dvec2> all;
            for (size_t c = 0; c < channels; ++c) {
                if (!bounds[c]) continue;
                if (!all) all = bounds[c];
                all->x = std::min(all->x, bounds[c]->x);
                all->y = std::max(all->y, bounds[c]->y);
            }
            bounds.fill(all);
        }
    }

    struct alignas(16) Params {
        vec4 minimum;
        vec4 reciprocal;
        uint32_t bytes;
        uint32_t signedOutput;
        uint32_t preserveAlpha;
        uint32_t padding;
    };
    static_assert(sizeof(Params) == 48);
    Params params{};
    const auto floating = format->getNumericType() == NumericType::Float;
    params.bytes = !floating;
    params.signedOutput = floating && signNormalized_.get();
    params.preserveAlpha = preserveAlpha;
    for (size_t c = 0; c < channels; ++c) {
        if (!bounds[c]) continue;
        auto interval = *bounds[c];
        if (signNormalized_) {
            const auto absMax = glm::compMax(glm::abs(interval));
            interval = {-absMax, absMax};
        }
        if (interval.x < interval.y) {
            params.minimum[c] = static_cast<float>(interval.x);
            params.reciprocal[c] = static_cast<float>(1.0 / (interval.y - interval.x));
        }
    }

    output.dataMap.dataRange =
        params.signedOutput ? dvec2{-1, 1} : DataMapper::defaultDataRangeFor(format);
    output.dataMap.valueRange = signNormalized_ ? dvec2{-1, 1} : dvec2{0, 1};
    const std::array textures{&src.resource()};
    render({*output.getEditableRepresentation<LayerWebGPU>()}, {.label = shader_.label(),
                                                                .shader = shader_.source(),
                                                                .uniforms = uniforms(params),
                                                                .textures = textures});
}

const ProcessorInfo ImageNormalizationProcessor::processorInfo_{
    "org.inviwo.webgpu.ImageNormalization", "Image Normalization (WebGPU)", "Image Operation",
    CodeState::Experimental, Tag{"WebGPU"}};
const ProcessorInfo& ImageNormalizationProcessor::getProcessorInfo() const {
    return processorInfo_;
}

ImageNormalizationProcessor::ImageNormalizationProcessor(InviwoApplication* app)
    : Normalization{app, Input::Image} {
    addPorts(inport_, outport_);
}
void ImageNormalizationProcessor::process() {
    const auto input = inport_.getData();
    auto result = filteredImage(*input, input->getDataFormat());
    normalize(*input->getColorLayer(), *result->getColorLayer(), inport_.isChanged());
    outport_.setData(result);
}

const ProcessorInfo LayerNormalization::processorInfo_{
    "org.inviwo.webgpu.LayerNormalization", "Layer Normalization (WebGPU)", "Layer Operation",
    CodeState::Experimental, Tag{"WebGPU"}};
const ProcessorInfo& LayerNormalization::getProcessorInfo() const { return processorInfo_; }

LayerNormalization::LayerNormalization(InviwoApplication* app) : Normalization{app, Input::Layer} {
    addPorts(inport_, outport_);
    addProperty(enabled_);
}
void LayerNormalization::process() {
    const auto input = inport_.getData();
    if (!enabled_) {
        invalidateRanges();
        outport_.setData(input);
        return;
    }
    auto result = std::make_shared<Layer>(*input, noData);
    result->copyMetaDataFrom(*input);
    normalize(*input, *result, inport_.isChanged());
    outport_.setData(result);
}

}  // namespace inviwo::webgpu
