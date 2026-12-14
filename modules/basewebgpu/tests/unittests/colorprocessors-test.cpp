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

#include "webgpufixture.h"

#include <inviwo/basewebgpu/processors/colorprocessors.h>
#include <inviwo/basewebgpu/processors/normalization.h>
#include <inviwo/webgpu/image/imagewebgpu.h>
#include <inviwo/webgpu/image/layerwebgpu.h>
#include <inviwo/core/datastructures/image/image.h>
#include <inviwo/core/datastructures/image/layer.h>
#include <inviwo/core/datastructures/image/layerram.h>

#include <array>
#include <cmath>
#include <limits>

namespace inviwo::webgpu {

namespace {

class WebGPUColor : public WebGPUFixture {
protected:
    void SetUp() override {
        WebGPUFixture::SetUp();
        if (HasFailure() || IsSkipped()) return;
        image = std::make_shared<Image>(size2_t{5, 3}, DataVec4Float32::get());
        auto& dst = *image->getEditableRepresentation<ImageWebGPU>();
        std::array<vec4, 15> values{};
        values.fill(vec4{0.25f, 0.5f, 0.75f, 0.625f});
        dst.editableLayer(LayerType::Color).upload(std::as_bytes(std::span{values}));
        std::array<float, 15> depths{};
        depths.fill(0.375f);
        dst.editableLayer(LayerType::Depth).upload(std::as_bytes(std::span{depths}));
        input.setData(image);
        input.setValid();
        layer.setData(std::shared_ptr<Layer>{image, image->getColorLayer()});
        layer.setValid();
    }

    std::shared_ptr<const Image> run(ImageFilter& proc) {
        auto* port = proc.getInport("inputImage");
        if (!port->isConnected()) port->connectTo(&input);
        proc.process();
        return dynamic_cast<ImageOutport&>(*proc.getOutport("outputImage")).getData();
    }
    std::shared_ptr<const Layer> run(LayerFilter& proc) {
        auto* port = proc.getInport("inport");
        if (!port->isConnected()) port->connectTo(&layer);
        proc.process();
        return dynamic_cast<LayerOutport&>(*proc.getOutport("outport")).getData();
    }

    std::shared_ptr<Image> image;
    ImageOutport input{"image"};
    LayerOutport layer{"layer"};
};

TEST_F(WebGPUColor, NormalizeFiniteChannels) {
    std::array<vec4, 15> values;
    values.fill(vec4{0, 3, 5, 0.625f});
    values.front() = vec4{-4, 1, 5, 0.5f};
    values.back() = vec4{2, 9, std::numeric_limits<float>::infinity(), 1};
    auto& color = *image->getColorLayer()->getEditableRepresentation<LayerWebGPU>();
    color.upload(std::as_bytes(std::span{values}));

    ImageNormalizationProcessor normal{app.get()};
    normal.getInport("inputImage")->connectTo(&input);
    auto& output = dynamic_cast<ImageOutport&>(*normal.getOutport("outputImage"));
    const auto evaluate = [&]() {
        normal.process();
        normal.setValid();
        return output.getData();
    };
    auto result = evaluate();
    EXPECT_EQ(normal.getProperty<DoubleVec4Property>("dataMin")->get(), dvec4(-4, 1, 5, 0.5));
    EXPECT_EQ(normal.getProperty<DoubleVec4Property>("dataMax")->get(), dvec4(2, 9, 5, 1));
    auto px = result->readPixel({2, 1}, LayerType::Color);
    EXPECT_NEAR(px.r, 4.0 / 13, 1e-6);
    EXPECT_NEAR(px.g, 7.0 / 13, 1e-6);
    EXPECT_NEAR(px.b, 9.0 / 13, 1e-6);
    EXPECT_EQ(px.a, 0.625);
    EXPECT_EQ(result->readPixel({2, 1}, LayerType::Depth).x, 0.375);
    EXPECT_EQ(result->readPixel({4, 2}, LayerType::Color).b, 0);
    normal.getProperty<BoolProperty>("normalizeSeparately")->set(true);
    px = evaluate()->readPixel({2, 1}, LayerType::Color);
    EXPECT_NEAR(px.r, 2.0 / 3, 1e-6);
    EXPECT_EQ(px.g, 0.25);
    EXPECT_EQ(px.b, 0);
    EXPECT_EQ(px.a, 0.625);
    normal.getProperty<BoolProperty>("signNormalized")->set(true);
    result = evaluate();
    EXPECT_EQ(result->getColorLayer()->dataMap.dataRange, dvec2(-1, 1));
    EXPECT_EQ(result->getColorLayer()->dataMap.valueRange, dvec2(-1, 1));
    px = result->readPixel({4, 2}, LayerType::Color);
    EXPECT_EQ(px, dvec4(0.5, 1, 0, 1));
    EXPECT_EQ(runtime->transferStats().rangeReadbacks, 1);
    EXPECT_EQ(runtime->transferStats().rangeBytes, 32);
    EXPECT_EQ(runtime->transferStats().downloads, 0);

    LayerNormalization filter{app.get()};
    filter.getInport("inport")->connectTo(&layer);
    auto& out = dynamic_cast<LayerOutport&>(*filter.getOutport("outport"));
    filter.getProperty<BoolProperty>("normalizeIndividually")->set(true);
    filter.process();
    EXPECT_EQ(out.getData()->getRepresentation<LayerRAM>()->getAsDVec4({2, 1}).a, 0.25);
    filter.getProperty<BoolProperty>("enabled")->set(false);
    filter.process();
    EXPECT_EQ(out.getData(), layer.getData());
    EXPECT_EQ(runtime->transferStats().rangeReadbacks, 2);
}

TEST_F(WebGPUColor, ManualRangeAndStoredBytes) {
    auto bytes = std::make_shared<Image>(size2_t{3, 1});
    const auto upload = [&](uint8_t high) {
        const std::array<glm::u8vec4, 3> values{
            glm::u8vec4{10, 30, 60, 2}, glm::u8vec4{30, 60, 90, 13}, glm::u8vec4{50, 90, high, 1}};
        bytes->getColorLayer()->getEditableRepresentation<LayerWebGPU>()->upload(
            std::as_bytes(std::span{values}));
        input.setData(bytes);
        input.setValid();
    };
    upload(120);
    ImageNormalizationProcessor normal{app.get()};
    normal.getInport("inputImage")->connectTo(&input);
    auto& output = dynamic_cast<ImageOutport&>(*normal.getOutport("outputImage"));
    normal.getProperty<BoolProperty>("useManualRange")->set(true);
    normal.getProperty<DoubleMinMaxProperty>("range")->set(dvec2{30, 90});
    normal.process();
    normal.setValid();
    auto result = output.getData();
    EXPECT_EQ(result->readPixel({1, 0}, LayerType::Color), dvec4(0, 128, 255, 13));
    EXPECT_EQ(result->readPixel({2, 0}, LayerType::Color).b, 255);
    EXPECT_EQ(runtime->transferStats().rangeReadbacks, 0);
    normal.getProperty<BoolProperty>("useManualRange")->set(false);
    normal.getProperty<BoolProperty>("normalizeSeparately")->set(true);
    normal.process();
    normal.setValid();
    result = output.getData();
    EXPECT_EQ(result->readPixel({1, 0}, LayerType::Color), dvec4(128, 128, 128, 13));
    EXPECT_EQ(result->getColorLayer()->dataMap.dataRange, dvec2(0, 255));
    EXPECT_EQ(runtime->transferStats().rangeReadbacks, 1);
    upload(210);
    normal.process();
    EXPECT_EQ(output.getData()->readPixel({1, 0}, LayerType::Color).b, 51);
    EXPECT_EQ(runtime->transferStats().rangeReadbacks, 2);
    EXPECT_EQ(runtime->transferStats().downloads, 0);
}

TEST_F(WebGPUColor, GrayscaleAndGamma) {
    ImageGrayscale gray{app.get()};
    const std::array<double, 6> expected{0.25 * 0.299 + 0.5 * 0.587 + 0.75 * 0.114,
                                         0.25 * 0.2126 + 0.5 * 0.7152 + 0.75 * 0.0722,
                                         0.5,
                                         0.25,
                                         0.5,
                                         0.75};
    for (size_t i = 0; i < expected.size(); ++i) {
        gray.getProperty<OptionPropertyInt>("luminanceModel")->setSelectedIndex(i);
        const auto result = run(gray);
        const auto pixel = result->readPixel({4, 2}, LayerType::Color);
        EXPECT_NEAR(pixel.x, expected[i], 1e-6);
        EXPECT_EQ(pixel.x, pixel.y);
        EXPECT_EQ(pixel.x, pixel.z);
        EXPECT_EQ(pixel.a, 0.625);
        EXPECT_EQ(result->readPixel({4, 2}, LayerType::Depth).x, 0.375);
    }
    ImageGamma gamma{app.get()};
    gamma.getProperty<FloatProperty>("gammaFactor")->set(2.0f);
    const auto pixel = run(gamma)->readPixel({4, 2}, LayerType::Color);
    EXPECT_NEAR(pixel.x, 0.0625, 1e-6);
    EXPECT_NEAR(pixel.y, 0.25, 1e-6);
    EXPECT_NEAR(pixel.z, 0.5625, 1e-6);
    EXPECT_EQ(pixel.a, 0.625);
    EXPECT_EQ(runtime->transferStats().downloads, 0);
    EXPECT_EQ(runtime->transferStats().renderPipelines, 1);

    LayerGrayscale filter{app.get()};
    const auto result = run(filter);
    EXPECT_NEAR(result->getRepresentation<LayerRAM>()->getAsDVec4({2, 1}).x, expected[0], 1e-6);
    filter.getProperty<BoolProperty>("enabled")->set(false);
    EXPECT_EQ(run(filter), layer.getData());
}

TEST_F(WebGPUColor, ThresholdEqualityAndPrecision) {
    ImageBinary binary{app.get()};
    LayerBinary mask{app.get()};
    for (auto* proc : std::array<Processor*, 2>{&binary, &mask}) {
        proc->getProperty<OptionPropertyInt>("channel")->setSelectedIndex(1);
    }
    for (size_t i = 0; i < 4; ++i) {
        binary.getProperty<OptionPropertyString>("comparison")->setSelectedIndex(i);
        mask.getProperty<OptionPropertyString>("comparison")->setSelectedIndex(i);
        auto result = run(binary);
        auto data = run(mask);
        ASSERT_EQ(result->getDataFormat(), DataUInt8::get());
        ASSERT_EQ(data->getDataFormat(), DataFloat32::get());
        EXPECT_EQ(result->getColorLayer()->getSwizzleMask(), swizzlemasks::defaultColor(1));
        EXPECT_EQ(data->getSwizzleMask(), swizzlemasks::defaultData(1));
        EXPECT_EQ(result->getColorLayer()->dataMap.dataRange, dvec2(0, 255));
        EXPECT_EQ(data->dataMap.valueRange, dvec2(0, 1));
        EXPECT_EQ(result->readPixel({1, 1}, LayerType::Color).x, i % 2 ? 255 : 0);
        EXPECT_EQ(data->getRepresentation<LayerRAM>()->getAsDVec4({1, 1}).x, i % 2 ? 1 : 0);
    }
    EXPECT_EQ(runtime->transferStats().renderPipelines, 2);
}

TEST_F(WebGPUColor, TransferFunctionAndRange) {
    image->getColorLayer()->dataMap.dataRange = {-0.25, 1.75};
    ImageColorMapping mapping{app.get()};
    LayerColorMapping layerMapping{app.get()};
    const TransferFunction tf{
        {{.pos = 0.0, .color = {0, 0, 1, 1}}, {.pos = 1.0, .color = {1, 0, 0, 0}}}};
    for (auto* proc : std::array<Processor*, 2>{&mapping, &layerMapping}) {
        proc->getProperty<TransferFunctionProperty>("transferFunction")->set(tf);
    }
    const auto result = run(mapping);
    const auto p = result->readPixel({4, 2}, LayerType::Color);
    EXPECT_NEAR(p.r, 0.25, 1e-6);
    EXPECT_NEAR(p.b, 0.75, 1e-6);
    EXPECT_NEAR(p.a, 0.75, 1e-6);
    const auto initial = runtime->transferStats();
    run(mapping);
    EXPECT_EQ(runtime->transferStats().uploads, initial.uploads);
    EXPECT_EQ(runtime->transferStats().downloads, 0);
    const auto output = run(layerMapping);
    EXPECT_EQ(output->getSwizzleMask(), swizzlemasks::rgba);
    EXPECT_EQ(output->getRepresentation<LayerRAM>()->getAsDVec4({4, 2}), p);
}

TEST_F(WebGPUColor, CombineWithOptionalAlphaAndMixedPrecision) {
    ImageChannelSelect select{app.get()};
    select.getProperty<OptionPropertyInt>("channel")->setSelectedIndex(2);
    auto blue = run(select);
    ASSERT_EQ(blue->getDataFormat(), DataFloat32::get());
    EXPECT_EQ(blue->getColorLayer()->getSwizzleMask(), swizzlemasks::luminance);
    EXPECT_EQ(blue->readPixel({0, 0}, LayerType::Color).r, 0.75);
    ImageOutport single{"single"};
    single.setData(blue);
    single.setValid();
    ImageOutport bytes{"bytes"};
    auto rgb = std::make_shared<Image>(size2_t{5, 3}, DataVec3UInt8::get());
    std::array<uint8_t, 45> data{};
    data.fill(51);
    rgb->getColorLayer()->getEditableRepresentation<LayerWebGPU>()->upload(
        std::as_bytes(std::span{data}));
    bytes.setData(rgb);
    bytes.setValid();
    ImageChannelCombine combine{app.get()};
    combine.getInport("inport0")->connectTo(&input);
    combine.getInport("inport1")->connectTo(&bytes);
    combine.getInport("inport2")->connectTo(&single);
    combine.getProperty<OptionPropertyInt>("redChannel")->setSelectedIndex(1);
    combine.getProperty<OptionPropertyInt>("blueChannel")->setSelectedIndex(2);
    combine.getProperty<FloatProperty>("alpha")->set(0.125f);
    auto& out = dynamic_cast<ImageOutport&>(*combine.getOutport("outport"));
    combine.process();
    ASSERT_EQ(out.getData()->getDataFormat(), DataVec4Float32::get());
    const auto pixel = out.getData()->readPixel({0, 0}, LayerType::Color);
    EXPECT_EQ(pixel.r, 0.5);
    EXPECT_NEAR(pixel.g, 0.2, 1e-6);
    EXPECT_EQ(pixel.b, 0.75);
    EXPECT_EQ(pixel.a, 0.125);
    combine.getInport("inport3")->connectTo(&input);
    combine.getProperty<OptionPropertyInt>("alphaChannel")->setSelectedIndex(3);
    combine.process();
    EXPECT_EQ(out.getData()->readPixel({0, 0}, LayerType::Color).a, 0.625);
    EXPECT_EQ(runtime->transferStats().downloads, 0);
    bytes.setData(std::make_shared<Image>(size2_t{4, 3}));
    EXPECT_THROW(combine.process(), Exception);
}

TEST_F(WebGPUColor, LayerSelectionAndPicking) {
    auto& gpu = *image->getEditableRepresentation<ImageWebGPU>();
    std::array<glm::u8vec4, 15> labels{};
    labels.fill({42, 23, 11, 255});
    gpu.editableLayer(LayerType::Picking).upload(std::as_bytes(std::span{labels}));
    ImageLayer select{app.get()};
    select.getInport("inport")->connectTo(&input);
    auto& port = dynamic_cast<ImageOutport&>(*select.getOutport("outport"));
    auto* choice = select.getProperty<OptionPropertyInt>("outputLayer");
    choice->setSelectedIdentifier("depth");
    select.process();
    EXPECT_EQ(port.getData()->readPixel({1, 1}, LayerType::Color), dvec4(96, 96, 96, 255));
    EXPECT_EQ(port.getData()->readPixel({1, 1}, LayerType::Picking), dvec4(42, 23, 11, 255));
    choice->setSelectedIdentifier("picking");
    select.process();
    EXPECT_EQ(port.getData()->readPixel({1, 1}, LayerType::Color), dvec4(42, 23, 11, 255));
    EXPECT_EQ(port.getData()->readPixel({1, 1}, LayerType::Depth).x, 0.375);
    choice->setSelectedIdentifier("color0");
    select.process();
    EXPECT_EQ(port.getData()->readPixel({1, 1}, LayerType::Color), dvec4(64, 128, 191, 159));
    choice->setSelectedIdentifier("color1");
    EXPECT_THROW(select.process(), Exception);
    EXPECT_EQ(runtime->transferStats().downloads, 0);
}

TEST_F(WebGPUColor, DepthCompositeAndMixing) {
    constexpr size2_t pos{2, 1};
    auto other = std::make_shared<Image>(size2_t{5, 3}, DataVec4Float32::get());
    auto& src = *image->getEditableRepresentation<ImageWebGPU>();
    auto& dst = *other->getEditableRepresentation<ImageWebGPU>();
    const auto fill = [](LayerWebGPU& layer, auto value) {
        std::array<decltype(value), 15> pixels;
        pixels.fill(value);
        layer.upload(std::as_bytes(std::span{pixels}));
    };
    fill(src.editableLayer(LayerType::Picking), glm::u8vec4{6, 7, 8, 255});
    fill(dst.editableLayer(LayerType::Color), vec4{0.75f, 0.25f, 0.5f, 0.5f});
    fill(dst.editableLayer(LayerType::Depth), 0.125f);
    fill(dst.editableLayer(LayerType::Picking), glm::u8vec4{1, 2, 3, 255});
    ImageOutport second{"second"};
    second.setData(other);
    second.setValid();
    ImageMixer mixer{app.get()};
    mixer.getInport("inport0")->connectTo(&input);
    mixer.getInport("inport1")->connectTo(&second);
    auto& port = dynamic_cast<ImageOutport&>(*mixer.getOutport("outport"));
    constexpr std::array<double, 12> expected{0.5,       0.453125, 0.1875, 0.8125, 0.375, 0.625,
                                              1.0 / 3.0, 1.0,      -0.5,   0.5,    0.25,  0.75};
    auto* mode = mixer.getProperty<OptionPropertyInt>("blendMode");
    for (size_t i = 0; i < expected.size(); ++i) {
        mode->setSelectedIndex(i);
        mixer.process();
        auto result = port.getData();
        EXPECT_NEAR(result->readPixel(pos, LayerType::Color).x, expected[i], 1e-6) << i;
        EXPECT_EQ(result->readPixel(pos, LayerType::Depth).x, 0.125);
        EXPECT_EQ(result->readPixel(pos, LayerType::Picking), dvec4(6, 7, 8, 255));
    }
    mode->setSelectedIdentifier("subtraction");
    mixer.getProperty<BoolProperty>("clamp")->set(true);
    mixer.process();
    EXPECT_EQ(port.getData()->readPixel(pos, LayerType::Color).x, 0);
    EXPECT_EQ(runtime->transferStats().renderPipelines, 1);

    ImageCompositeProcessor compositor{app.get()};
    compositor.getInport("imageInport1")->connectTo(&input);
    compositor.getInport("imageInport2")->connectTo(&second);
    auto& out = dynamic_cast<ImageOutport&>(*compositor.getOutport("outport"));
    compositor.process();
    EXPECT_EQ(out.getData()->readPixel(pos, LayerType::Depth).x, 0.125);
    EXPECT_EQ(out.getData()->readPixel(pos, LayerType::Color), dvec4(128, 96, 159, 207));
    EXPECT_EQ(out.getData()->readPixel(pos, LayerType::Picking), dvec4(1, 2, 3, 255));
    fill(dst.editableLayer(LayerType::Depth), 0.375f);
    compositor.process();
    EXPECT_EQ(out.getData()->readPixel(pos, LayerType::Picking), dvec4(1, 2, 3, 255));
    fill(dst.editableLayer(LayerType::Picking), glm::u8vec4{0});
    compositor.process();
    EXPECT_EQ(out.getData()->readPixel(pos, LayerType::Picking), dvec4(6, 7, 8, 255));
    fill(dst.editableLayer(LayerType::Color), vec4{1});
    compositor.process();
    EXPECT_EQ(out.getData()->readPixel(pos, LayerType::Picking), dvec4(0));
    fill(dst.editableLayer(LayerType::Depth), 0.875f);
    compositor.process();
    EXPECT_EQ(out.getData()->readPixel(pos, LayerType::Picking), dvec4(6, 7, 8, 255));
    EXPECT_EQ(out.getData()->readPixel(pos, LayerType::Depth).x, 0.375);
    EXPECT_EQ(runtime->transferStats().downloads, 0);
}

}  // namespace
}  // namespace inviwo::webgpu
