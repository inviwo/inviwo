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

#include <inviwo/basewebgpu/processors/stencilprocessors.h>
#include <inviwo/webgpu/image/imagewebgpu.h>
#include <inviwo/webgpu/image/layerwebgpu.h>
#include <inviwo/core/datastructures/image/image.h>
#include <inviwo/core/datastructures/image/layer.h>
#include <inviwo/core/datastructures/image/layerram.h>
#include <modules/base/processors/imagesource.h>

#include <array>
#include <cmath>

namespace inviwo::webgpu {

namespace {

class WebGPUStencil : public WebGPUFixture {
protected:
    static constexpr size2_t dims{7, 5};
    void SetUp() override {
        WebGPUFixture::SetUp();
        if (HasFailure() || IsSkipped()) return;
        source = std::make_unique<ImageSource>(app.get());
        image = std::make_shared<Image>(dims, DataVec4Float32::get());
        auto& dst = *image->getEditableRepresentation<ImageWebGPU>();
        std::array<float, 35> depth;
        depth.fill(0.625f);
        dst.editableLayer(LayerType::Depth).upload(std::as_bytes(std::span{depth}));
        auto& port = dynamic_cast<ImageOutport&>(*source->getOutport("image"));
        port.setData(image);
        port.setValid();
    }

    template <typename F>
    void fill(F pixel) {
        std::array<vec4, 35> values;
        for (size_t y = 0; y < dims.y; ++y) {
            for (size_t x = 0; x < dims.x; ++x) values[y * dims.x + x] = pixel(float(x), float(y));
        }
        image->getColorLayer()->getEditableRepresentation<LayerWebGPU>()->upload(
            std::as_bytes(std::span{values}));
    }

    std::shared_ptr<const Image> run(ImageStencil& proc) {
        auto* port = proc.getInport("inputImage");
        if (!port->isConnected()) port->connectTo(source->getOutport("image"));
        proc.process();
        return dynamic_cast<ImageOutport&>(*proc.getOutport("outputImage")).getData();
    }

    std::unique_ptr<ImageSource> source;
    std::shared_ptr<Image> image;
};

TEST_F(WebGPUStencil, ObliqueGradient) {
    fill([](float x, float y) { return vec4{x + 2 * y, 3 * x - y, 0, 1}; });
    auto* color = image->getColorLayer();
    color->setBasis(dmat3{{2, 0, 0}, {1, 1, 0}, {0, 0, 1}});
    color->dataMap.dataRange = {-8, 24};
    ImageGradient gradient{app.get()};
    gradient.getProperty<OptionPropertyInt>("channel")->setSelectedIndex(1);
    auto result = run(gradient);
    ASSERT_EQ(result->getDataFormat(), DataVec2Float32::get());
    const auto* output = result->getColorLayer();
    EXPECT_EQ(output->getSwizzleMask(), swizzlemasks::defaultData(2));
    EXPECT_EQ(output->getBasis(), color->getBasis());
    EXPECT_NEAR(output->dataMap.dataRange.x, -84, 1e-5);
    EXPECT_NEAR(output->dataMap.valueRange.y, 84, 1e-5);
    // Inverse metric is [[1/2, -1/2], [-1/2, 1]]. The normalized derivatives
    // of the second channel are (21, -5)/32 at an interior texel.
    const auto center = result->readPixel({3, 2}, LayerType::Color);
    EXPECT_NEAR(center.x, 13.0 / 32, 1e-6);
    EXPECT_NEAR(center.y, -15.5 / 32, 1e-6);
    EXPECT_EQ(result->readPixel({3, 2}, LayerType::Depth).x, 0.625);
    const auto corner = result->readPixel({0, 0}, LayerType::Color);
    EXPECT_NEAR(corner.x, center.x / 2, 1e-6);
    EXPECT_NEAR(corner.y, center.y / 2, 1e-6);
    EXPECT_EQ(runtime->transferStats().downloads, 0);

    LayerOutport layer{"layer"};
    layer.setData(std::shared_ptr<Layer>{image, color});
    layer.setValid();
    LayerGradient filter{app.get()};
    filter.getInport("inport")->connectTo(&layer);
    filter.getProperty<OptionPropertyInt>("channel")->setSelectedIndex(1);
    auto& out = dynamic_cast<LayerOutport&>(*filter.getOutport("outport"));
    filter.process();
    EXPECT_EQ(out.getData()->getRepresentation<LayerRAM>()->getAsDVec2({3, 2}), dvec2(center));
    filter.getProperty<BoolProperty>("enabled")->set(false);
    filter.process();
    EXPECT_EQ(out.getData(), layer.getData());
    color->dataMap.dataRange = {7, 7};
    EXPECT_EQ(dvec2(run(gradient)->readPixel({3, 2}, LayerType::Color)), dvec2(0));
    color->setBasis(dmat3(0));
    EXPECT_THROW(run(gradient), Exception);
}

TEST_F(WebGPUStencil, JacobianColumnsAndWrap) {
    fill([](float x, float y) { return vec4{x + 2 * y, 3 * x - y, 0, 1}; });
    image->getColorLayer()->setWrapping({Wrapping::Repeat, Wrapping::Mirror});
    Jacobian2D jacobian{app.get()};
    EXPECT_EQ(run(jacobian)->readPixel({3, 2}, LayerType::Color), dvec4(7, 15, 14, -5));
    const auto initial = runtime->transferStats();
    jacobian.getProperty<BoolProperty>("renormalization")->set(false);
    auto result = run(jacobian);
    EXPECT_EQ(result->readPixel({3, 2}, LayerType::Color), dvec4(1, 3, 2, -1));
    EXPECT_EQ(result->readPixel({0, 0}, LayerType::Color), dvec4(-2.5, -7.5, 1, -0.5));
    EXPECT_EQ(runtime->transferStats().renderPipelines, initial.renderPipelines);
    EXPECT_EQ(runtime->transferStats().downloads, 0);
}

TEST_F(WebGPUStencil, EdgesAndSharpening) {
    fill([](float x, float) { return vec4{vec3{x}, 0.25f}; });
    FindEdges edges{app.get()};
    edges.getProperty<FloatProperty>("alpha")->set(1.0f);
    const auto edge = run(edges)->readPixel({3, 2}, LayerType::Color);
    EXPECT_NEAR(edge.r, std::sqrt(20.0), 1e-5);
    EXPECT_EQ(edge.a, 1);
    ImageHighPass high{app.get()};
    EXPECT_EQ(run(high)->readPixel({3, 2}, LayerType::Color), dvec4(1, 1, 1, 0.25));
    high.getProperty<BoolProperty>("sharpen")->set(true);
    EXPECT_EQ(run(high)->readPixel({3, 2}, LayerType::Color), dvec4(4, 4, 4, 0.25));
    image->getColorLayer()->setInterpolation(InterpolationType::Nearest);
    EXPECT_EQ(run(high)->readPixel({3, 2}, LayerType::Color), dvec4(3.5, 3.5, 3.5, 0.25));
    high.getProperty<IntProperty>("kernelSize")->set(1);
    EXPECT_EQ(run(high)->readPixel({3, 2}, LayerType::Color), dvec4(3, 3, 3, 0.25));
    EXPECT_EQ(runtime->transferStats().downloads, 0);
}

TEST_F(WebGPUStencil, SeparableBlur) {
    fill([](float x, float y) { return vec4{x == 3 && y == 2 ? 1.f : 0.f, 0, 0, 0.25f}; });
    ImageLowPass low{app.get()};
    const auto blurred = run(low);
    const auto sum = 1.0 + 2.0 * (std::exp(-0.5) + std::exp(-2.0));
    const auto center = blurred->readPixel({3, 2}, LayerType::Color);
    EXPECT_NEAR(center.x, 1.0 / (sum * sum), 1e-6);
    EXPECT_EQ(center.a, 0.25);
    EXPECT_NEAR(blurred->readPixel({2, 1}, LayerType::Color).x, std::exp(-1.0) / (sum * sum), 1e-6);
    EXPECT_EQ(blurred->readPixel({3, 2}, LayerType::Depth).x, 1);
    EXPECT_EQ(blurred->readPixel({3, 2}, LayerType::Picking), dvec4(0));
    low.getProperty<FloatProperty>("sigma")->set(0.0f);
    EXPECT_EQ(run(low)->readPixel({3, 2}, LayerType::Color).x, 1);
    low.getProperty<BoolProperty>("gaussian")->set(false);
    EXPECT_NEAR(run(low)->readPixel({3, 2}, LayerType::Color).x, 1.0 / 9, 1e-6);
    low.getProperty<IntProperty>("kernelSize")->set(2);
    EXPECT_EQ(run(low)->readPixel({3, 2}, LayerType::Color).x, 0.25);
    low.getProperty<IntProperty>("kernelSize")->set(9);
    image->getColorLayer()->setWrapping({Wrapping::Repeat, Wrapping::Mirror});
    fill([](float x, float y) { return vec4{x == 0 && y == 0 ? 1.f : 0.f, 0, 0, 1}; });
    EXPECT_NEAR(run(low)->readPixel({6, 0}, LayerType::Color).x, 2.0 / 81, 1e-6);
    EXPECT_EQ(runtime->transferStats().downloads, 0);
}

}  // namespace
}  // namespace inviwo::webgpu
