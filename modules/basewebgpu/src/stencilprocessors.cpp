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

#include <inviwo/basewebgpu/processors/stencilprocessors.h>
#include "renderutils.h"

#include <inviwo/webgpu/image/layerwebgpu.h>
#include <inviwo/core/datastructures/coordinatetransformer.h>
#include <inviwo/core/datastructures/image/layer.h>
#include <inviwo/core/util/exception.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace inviwo::webgpu {

namespace {

// The values correspond to the operation switch in stencil.wgsl.
enum class Stencil : uint32_t { Gradient, Jacobian, Edges, HighPass, Horizontal, Vertical };

struct alignas(16) Params {
    uvec4 channels{};
    uvec2 wrapping{};
    uint32_t linear = 0;
    Stencil operation;
    vec4 metric{};
    uint32_t channel = 0;
    uint32_t width = 0;
    float scale = 1.0f;
    float alpha = 0.0f;
};
static_assert(sizeof(Params) == 64);

void apply(ShaderSource& shader, const Layer& input, Layer& output, Params params) {
    checkSampleFormat(*input.getDataFormat());
    if (input.getLayerType() != LayerType::Color) throw Exception("Expected a color layer");
    const auto wrap = input.getWrapping();
    params.wrapping = uvec2{static_cast<uint32_t>(wrap[0]), static_cast<uint32_t>(wrap[1])};
    params.linear = input.getInterpolation() == InterpolationType::Linear;
    params.channels = sampleChannels(input);
    const std::array textures{&input.getRepresentation<LayerWebGPU>()->resource()};
    render({*output.getEditableRepresentation<LayerWebGPU>()}, {.label = shader.label(),
                                                                .shader = shader.source(),
                                                                .uniforms = uniforms(params),
                                                                .textures = textures});
}

void gradient(ShaderSource& shader, const Layer& input, Layer& output, int channel) {
    const auto range = input.dataMap.dataRange;
    const auto spacing = glm::compMax(glm::abs(input.getWorldSpaceGradientSpacing()));
    const auto metric = mat2{input.getCoordinateTransformer().getInverseMetricTensor()};
    if (!(spacing > 0) || !std::isfinite(glm::determinant(metric))) {
        throw Exception("Cannot compute a gradient on a degenerate layer basis");
    }
    const auto estimate = glm::compMax(glm::abs(range)) / spacing;
    output.setSwizzleMask(swizzlemasks::defaultData(2));
    output.dataMap.dataRange = {-estimate, estimate};
    output.dataMap.valueRange = output.dataMap.dataRange;
    // The offset of a normalized sample cancels in the central difference.
    const auto raw =
        input.getDataFormat()->getNumericType() == NumericType::UnsignedInteger ? 255.0 : 1.0;
    const auto scale = range.x == range.y ? 0.0 : raw / (range.y - range.x);
    apply(shader, input, output,
          {.operation = Stencil::Gradient,
           .metric = vec4{metric[0], metric[1]},
           .channel = static_cast<uint32_t>(channel),
           .scale = static_cast<float>(scale)});
}

}  // namespace

ImageStencil::ImageStencil(InviwoApplication* app)
    : RenderProcessor{app}, shader_{app, *this, "stencil.wgsl"} {
    addPorts(inport_, outport_);
}

const ProcessorInfo ImageGradient::processorInfo_{"org.inviwo.webgpu.ImageGradient",
                                                  "Image Gradient (WebGPU)", "Image Operation",
                                                  CodeState::Experimental, Tag{"WebGPU"}};
const ProcessorInfo& ImageGradient::getProcessorInfo() const { return processorInfo_; }

const ProcessorInfo LayerGradient::processorInfo_{"org.inviwo.webgpu.LayerGradient",
                                                  "Layer Gradient (WebGPU)", "Layer Operation",
                                                  CodeState::Experimental, Tag{"WebGPU"}};
const ProcessorInfo& LayerGradient::getProcessorInfo() const { return processorInfo_; }

const ProcessorInfo Jacobian2D::processorInfo_{"org.inviwo.webgpu.Jacobian2D",
                                               "Jacobian2D (WebGPU)", "Image Operation",
                                               CodeState::Experimental, Tag{"WebGPU"}};
const ProcessorInfo& Jacobian2D::getProcessorInfo() const { return processorInfo_; }

const ProcessorInfo FindEdges::processorInfo_{"org.inviwo.webgpu.FindEdges",
                                              "Image Find Edges (WebGPU)", "Image Operation",
                                              CodeState::Experimental, Tag{"WebGPU"}};
const ProcessorInfo& FindEdges::getProcessorInfo() const { return processorInfo_; }

const ProcessorInfo ImageHighPass::processorInfo_{"org.inviwo.webgpu.ImageHighPass",
                                                  "Image High Pass (WebGPU)", "Image Operation",
                                                  CodeState::Experimental, Tag{"WebGPU"}};
const ProcessorInfo& ImageHighPass::getProcessorInfo() const { return processorInfo_; }

const ProcessorInfo ImageLowPass::processorInfo_{"org.inviwo.webgpu.ImageLowPass",
                                                 "Image Low Pass (WebGPU)", "Image Operation",
                                                 CodeState::Experimental, Tag{"WebGPU"}};
const ProcessorInfo& ImageLowPass::getProcessorInfo() const { return processorInfo_; }

ImageGradient::ImageGradient(InviwoApplication* app) : ImageStencil{app} { addProperty(channel_); }
void ImageGradient::process() {
    const auto input = inport_.getData();
    auto result = filteredImage(*input, DataVec2Float32::get());
    gradient(shader_, *input->getColorLayer(), *result->getColorLayer(), channel_.get());
    outport_.setData(result);
}

LayerGradient::LayerGradient(InviwoApplication* app)
    : RenderProcessor{app}, shader_{app, *this, "stencil.wgsl"} {
    addPorts(inport_, outport_);
    addProperties(enabled_, channel_);
}
void LayerGradient::process() {
    const auto input = inport_.getData();
    if (!enabled_) {
        outport_.setData(input);
        return;
    }
    auto result =
        std::make_shared<Layer>(*input, noData, LayerConfig{.formatId = DataFormatId::Vec2Float32});
    result->copyMetaDataFrom(*input);
    gradient(shader_, *input, *result, channel_.get());
    outport_.setData(result);
}

Jacobian2D::Jacobian2D(InviwoApplication* app) : ImageStencil{app} {
    addProperty(renormalization_);
}
void Jacobian2D::process() {
    const auto input = inport_.getData();
    auto result = filteredImage(*input, DataVec4Float32::get());
    auto& output = *result->getColorLayer();
    output.setSwizzleMask(swizzlemasks::rgba);
    output.dataMap = DataMapper{DataVec4Float32::get()};
    apply(shader_, *input->getColorLayer(), output,
          {.operation = Stencil::Jacobian, .scale = renormalization_.get() ? 1.0f : 0.0f});
    outport_.setData(result);
}

FindEdges::FindEdges(InviwoApplication* app) : ImageStencil{app} { addProperty(alpha_); }
void FindEdges::process() {
    const auto input = inport_.getData();
    auto result = filteredImage(*input, input->getDataFormat());
    apply(shader_, *input->getColorLayer(), *result->getColorLayer(),
          {.operation = Stencil::Edges, .alpha = alpha_.get()});
    outport_.setData(result);
}

ImageHighPass::ImageHighPass(InviwoApplication* app) : ImageStencil{app} {
    addProperties(kernelSize_, sharpen_);
}
void ImageHighPass::process() {
    const auto input = inport_.getData();
    auto result = filteredImage(*input, input->getDataFormat());
    apply(shader_, *input->getColorLayer(), *result->getColorLayer(),
          {.operation = Stencil::HighPass,
           .width = static_cast<uint32_t>(kernelSize_.get()),
           .scale = sharpen_.get() ? 1.0f : 0.0f});
    outport_.setData(result);
}

ImageLowPass::ImageLowPass(InviwoApplication* app) : ImageStencil{app} {
    addProperties(kernelSize_, sigma_, gaussian_);
    kernelSize_.setVisible(false);
    gaussian_.onChange([this]() {
        kernelSize_.setVisible(!gaussian_.get());
        sigma_.setVisible(gaussian_.get());
    });
}
void ImageLowPass::process() {
    const auto input = inport_.getData();
    const auto& layer = *input->getColorLayer();
    checkSampleFormat(*layer.getDataFormat());
    const auto sigma = sigma_.get();
    if (gaussian_ && !std::isfinite(sigma)) throw Exception("Expected a finite Gaussian sigma");
    // Match ImageConvolution's 99% interval. A sub-texel kernel is an identity filter.
    const auto width = gaussian_ ? std::max(1u, static_cast<uint32_t>(sigma * 2.0 * 2.576))
                                 : static_cast<uint32_t>(kernelSize_.get());
    const auto scale = gaussian_ && width > 1 ? -0.5f / (sigma * sigma) : 0.0f;
    Layer horizontal{layer, noData};
    apply(shader_, layer, horizontal,
          {.operation = Stencil::Horizontal, .width = width, .scale = scale});

    // Like BaseGL's convolution, this processor returns only a filtered color layer.
    auto color = std::make_shared<Layer>(layer, noData);
    color->copyMetaDataFrom(layer);
    auto result = std::make_shared<Image>(color);
    result->copyMetaDataFrom(*input);
    clearImage(*result->getEditableRepresentation<ImageWebGPU>(), vec4{0});
    apply(shader_, horizontal, *color,
          {.operation = Stencil::Vertical, .width = width, .scale = scale});
    outport_.setData(result);
}

}  // namespace inviwo::webgpu
