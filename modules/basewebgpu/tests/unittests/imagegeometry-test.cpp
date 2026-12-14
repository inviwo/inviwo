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

#include <inviwo/basewebgpu/processors/imagegeometry.h>
#include <inviwo/webgpu/image/imagewebgpu.h>
#include <inviwo/webgpu/image/layerwebgpu.h>
#include <inviwo/webgpu/rendering/renderpass.h>
#include <inviwo/core/datastructures/image/image.h>
#include <inviwo/core/datastructures/image/layer.h>
#include <inviwo/core/interaction/events/mouseevent.h>
#include <inviwo/core/interaction/events/resizeevent.h>
#include <inviwo/core/interaction/events/touchevent.h>

#include <array>
#include <limits>

namespace inviwo::webgpu {

namespace {

// Fixed-size upstream image. Keep the actual data separate from requested sizes.
class Source : public Processor {
public:
    Source() { addPort(port); }
    const ProcessorInfo& getProcessorInfo() const override {
        static const ProcessorInfo info{"org.inviwo.test.Source", "Source", "Test",
                                        CodeState::Experimental, Tag{"WebGPU"}};
        return info;
    }
    void process() override {}
    void propagateEvent(Event* event, Outport*) override {
        if (const auto* e = event->getAs<ResizeEvent>()) requested = e->size();
        if (const auto* e = event->getAs<MouseEvent>()) {
            canvas = e->canvasSize();
            pos = e->pos();
            event->markAsUsed();
        }
    }

    template <size_t N = 2>
    std::shared_ptr<Image> fill(uint8_t id) {
        auto image = std::make_shared<Image>(size2_t{N, N}, DataVec4Float32::get());
        auto& dst = *image->getEditableRepresentation<ImageWebGPU>();
        std::array<vec4, N * N> ramp;
        std::array<glm::u8vec4, N * N> ids;
        std::array<float, N * N> depth;
        for (size_t i = 0; i != N * N; ++i) {
            ramp[i] = {float(i % N), float(i / N), id / 255.0f, 0.5f};
            ids[i] = {id, i, 3, 255};
            depth[i] = float(i + id) / 16;
        }
        dst.editableLayer(LayerType::Color).upload(std::as_bytes(std::span{ramp}));
        dst.editableLayer(LayerType::Picking).upload(std::as_bytes(std::span{ids}));
        dst.editableLayer(LayerType::Depth).upload(std::as_bytes(std::span{depth}));
        port.setData(image);
        port.setValid();
        return image;
    }
    ImageOutport port{"image", false};
    size2_t requested{0};
    uvec2 canvas{0};
    dvec2 pos{0};
};

using WebGPUViews = WebGPUFixture;

TEST_F(WebGPUViews, Resample) {
    Source src;
    auto image = src.fill(1);
    auto* color = image->getColorLayer();
    color->setBasis(dmat3{2.0});
    color->dataMap.dataRange = {-1, 5};
    color->setSwizzleMask(swizzlemasks::redGreen);
    ImageResample proc{app.get()};
    proc.getInport("inputImage")->connectTo(&src.port);
    auto& out = dynamic_cast<ImageOutport&>(*proc.getOutport("outputImage"));
    ImageInport sink{"sink"};
    ResizeEvent resize{{3, 3}};
    out.propagateEvent(&resize, &sink);
    proc.process();
    EXPECT_EQ(out.getDimensions(), size2_t(2));
    const auto stats = runtime->transferStats();
    auto& mode = *proc.getProperty<OptionPropertyInt>("outputSizeMode");
    mode.setSelectedIndex(1);
    proc.process();
    ASSERT_EQ(out.getDimensions(), size2_t(3));
    const auto result = out.getData();
    EXPECT_EQ(result->getDataFormat(), image->getDataFormat());
    EXPECT_EQ(result->getColorLayer()->getBasis(), color->getBasis());
    EXPECT_EQ(result->getColorLayer()->getSwizzleMask(), color->getSwizzleMask());
    EXPECT_EQ(result->getColorLayer()->dataMap.dataRange, color->dataMap.dataRange);
    for (size_t y = 0; y < 3; ++y) {
        for (size_t x = 0; x < 3; ++x) {
            const auto v = result->readPixel({x, y}, LayerType::Color);
            EXPECT_NEAR(v.r, x / 2.0, 1e-6);
            EXPECT_NEAR(v.g, y / 2.0, 1e-6);
            EXPECT_EQ(v.a, 0.5);
            const auto index = (x > 0) + 2 * (y > 0);
            EXPECT_EQ(result->readPixel({x, y}, LayerType::Picking), dvec4(1, index, 3, 255));
            EXPECT_EQ(result->readPixel({x, y}, LayerType::Depth).r, (index + 1) / 16.0);
        }
    }
    mode.setSelectedIndex(2);
    proc.getProperty<IntVec2Property>("targetResolution")->set({4, 1});
    color->setWrapping({Wrapping::Repeat, Wrapping::Mirror});
    proc.process();
    ASSERT_EQ(out.getDimensions(), size2_t(4, 1));
    EXPECT_EQ(out.getData()->readPixel({0, 0}, LayerType::Color).r, 0.25);
    EXPECT_EQ(out.getData()->readPixel({3, 0}, LayerType::Color).r, 0.75);
    color->setWrapping({Wrapping::Clamp, Wrapping::Clamp});
    mode.setSelectedIndex(0);
    proc.getProperty<OptionPropertyInt>("interpolationType")->setSelectedIndex(1);
    proc.process();
    EXPECT_NEAR(out.getData()->readPixel({0, 0}, LayerType::Color).x, 0.5, 1e-6);
    EXPECT_EQ(runtime->transferStats().downloads, 0);
    EXPECT_EQ(runtime->transferStats().renderPipelines, stats.renderPipelines);
}

TEST_F(WebGPUViews, Scaling) {
    Source src;
    auto image = src.fill(1);
    ImageScaling proc{app.get()};
    proc.getInport("inport")->connectTo(&src.port);
    auto& out = dynamic_cast<ImageOutport&>(*proc.getOutport("outport"));
    ImageInport sink{"sink"};
    ResizeEvent resize{{7, 5}};
    out.propagateEvent(&resize, &sink);
    EXPECT_EQ(src.requested, size2_t(7, 5));
    proc.process();
    EXPECT_EQ(out.getData(), image);
    auto& factor = *proc.getProperty<OptionPropertyDouble>("scalingFactor");
    factor.setSelectedIdentifier("two");
    EXPECT_EQ(src.requested, size2_t(3, 2));
    proc.process();
    ASSERT_EQ(out.getDimensions(), size2_t(7, 5));
    EXPECT_NEAR(out.getData()->readPixel({3, 2}, LayerType::Color).x, 0.5, 1e-6);
    EXPECT_EQ(out.getData()->readPixel({3, 2}, LayerType::Picking).y, 3);
    MouseEvent event{MouseButton::Left,          MouseState::Press, MouseButton::Left,
                     KeyModifiers{flags::empty}, {0.5, 0.75},       {7, 5}};
    proc.propagateEvent(&event, &out);
    EXPECT_TRUE(event.hasBeenUsed());
    EXPECT_EQ(src.canvas, uvec2(2));
    EXPECT_EQ(src.pos, dvec2(0.5, 0.75));
    EXPECT_EQ(event.canvasSize(), uvec2(7, 5));
    factor.setSelectedIdentifier("eight");
    EXPECT_EQ(src.requested, size2_t(1));
    factor.setSelectedIdentifier("custom");
    proc.getProperty<DoubleProperty>("customFactor")->set(0.5);
    EXPECT_EQ(src.requested, size2_t(14, 10));
    factor.setSelectedIdentifier("absolute");
    proc.getProperty<IntSize2Property>("absoluteSize")->set({6, 9});
    EXPECT_EQ(src.requested, size2_t(6, 9));
    image->getColorLayer()->setInterpolation(InterpolationType::Nearest);
    proc.process();
    EXPECT_EQ(out.getData()->readPixel({3, 2}, LayerType::Color).x, 1);
    proc.getProperty<BoolProperty>("enabled")->set(false);
    EXPECT_EQ(src.requested, size2_t(7, 5));
    proc.process();
    EXPECT_EQ(out.getData(), image);
    ResizeEvent smaller{{2, 1}};
    out.propagateEvent(&smaller, &sink);
    EXPECT_EQ(src.requested, size2_t(2, 1));
    EXPECT_EQ(image->getDimensions(), size2_t(2));
    EXPECT_EQ(runtime->transferStats().downloads, 0);
}

TEST_F(WebGPUViews, SubsetAndPan) {
    Source source;
    auto image = source.fill<4>(1);
    auto* color = image->getColorLayer();
    color->setBasis(dmat3{{4, 0, 0}, {2, 4, 0}, {0, 0, 1}});
    color->setOffset({-1, -1, 0});
    image->addColorLayer(std::make_shared<Layer>(size2_t{4}, DataUInt16::get()));
    ImageSubset crop{app.get()};
    crop.inport_.connectTo(&source.port);
    crop.process();
    EXPECT_EQ(crop.outport_.getData(), image);
    EXPECT_EQ(crop.rangeX_.get(), size2_t(0, 4));
    crop.rangeX_.set({1, 3});
    crop.rangeY_.set({1, 3});
    crop.process();
    const auto result = crop.outport_.getData();
    ASSERT_EQ(result->getDimensions(), size2_t(2));
    EXPECT_EQ(result->getRepresentation<ImageWebGPU>()->colorCount(), 1);
    EXPECT_EQ(result->getColorLayer()->getBasis(), dmat3({2, 0, 0}, {1, 2, 0}, {0, 0, 1}));
    EXPECT_EQ(result->getColorLayer()->getOffset(), dvec3(0.5, 0, 0));
    for (size_t y = 0; y < 2; ++y) {
        for (size_t x = 0; x < 2; ++x) {
            for (auto layer : {LayerType::Color, LayerType::Depth, LayerType::Picking}) {
                EXPECT_EQ(result->readPixel({x, y}, layer),
                          image->readPixel({x + 1, y + 1}, layer));
            }
        }
    }

    const auto mouse = [&](MouseState state, dvec2 p) {
        MouseEvent event{MouseButton::Left,          state, MouseButton::Left,
                         KeyModifiers{flags::empty}, p,     {2, 2}};
        crop.propagateEvent(&event, &crop.outport_);
        EXPECT_TRUE(event.hasBeenUsed());
    };
    mouse(MouseState::Press, {0, 0});
    mouse(MouseState::Move, {10, -10});
    mouse(MouseState::Release, {10, -10});
    EXPECT_EQ(source.canvas, uvec2(0));
    EXPECT_EQ(crop.rangeX_.get(), size2_t(0, 2));
    EXPECT_EQ(crop.rangeY_.get(), size2_t(2, 4));

    TouchDevice device;
    const auto touch = [&](TouchState state, dvec2 p) {
        TouchEvent event{{TouchPoint{1, state, p, {1, 0}, {1, 0}, {2, 2}, 1}},
                         &device,
                         KeyModifiers{flags::empty}};
        crop.propagateEvent(&event, &crop.outport_);
        EXPECT_TRUE(event.hasBeenUsed());
    };
    touch(TouchState::Started, {1, 0});
    touch(TouchState::Updated, {0, 1});
    touch(TouchState::Finished, {0, 1});
    EXPECT_EQ(crop.rangeX_.get(), size2_t(1, 3));
    EXPECT_EQ(crop.rangeY_.get(), size2_t(1, 3));
    crop.process();
    EXPECT_EQ(crop.outport_.getData()->readPixel({0, 0}, LayerType::Picking).g, 5);
    source.fill(1);
    crop.process();
    EXPECT_EQ(crop.outport_.getDimensions(), size2_t(1));
    EXPECT_EQ(runtime->transferStats().downloads, 0);
}

TEST_F(WebGPUViews, Layout) {
    std::array<Source, 4> sources;
    ImageLayout proc{app.get()};
    auto& in = *proc.getInport("multiinport");
    auto& out = dynamic_cast<ImageOutport&>(*proc.getOutport("outport"));
    auto& layout = *proc.getProperty<OptionProperty<ImageLayout::Layout>>("layout");
    ImageInport sink{"sink"};
    ResizeEvent resize{{7, 5}};
    for (size_t i = 0; i < sources.size(); ++i) {
        sources[i].fill(static_cast<uint8_t>(i + 1));
        in.connectTo(&sources[i].port);
    }
    out.propagateEvent(&resize, &sink);
    EXPECT_EQ(sources[0].requested, size2_t(3, 3));
    EXPECT_EQ(sources[3].requested, size2_t(4, 2));
    // IDs at the top left, top right, bottom left and bottom right.
    constexpr int corners[][4] = {{1, 1, 1, 1}, {1, 1, 2, 2}, {1, 2, 1, 2}, {1, 2, 3, 4},
                                  {1, 4, 3, 4}, {4, 1, 4, 3}, {4, 4, 1, 1}, {1, 4, 1, 4}};
    for (size_t i = 0; i < std::size(corners); ++i) {
        SCOPED_TRACE(i);
        layout.setSelectedIndex(i);
        proc.process();
        auto result = out.getData();
        ASSERT_EQ(result->getDimensions(), size2_t(7, 5));
        for (size_t j = 0; j < 4; ++j) {
            const size2_t p{6 * (j % 2), 4 * (1 - j / 2)};
            const auto id = result->readPixel(p, LayerType::Picking);
            EXPECT_EQ(id.x, corners[i][j]);
            EXPECT_EQ(result->readPixel(p, LayerType::Color).b, id.x);
            EXPECT_EQ(result->readPixel(p, LayerType::Depth).r, (id.x + id.y) / 16);
        }
    }
    layout.setSelectedIdentifier("verticalSplit");
    EXPECT_EQ(sources[0].requested, size2_t(3, 5));
    EXPECT_EQ(sources[1].requested, size2_t(4, 5));
    EXPECT_EQ(sources[2].requested, size2_t(1));
    EXPECT_FALSE(proc.isConnectionActive(&in, &sources[2].port));
    proc.process();
    const auto stats = runtime->transferStats();
    proc.getProperty<FloatProperty>("verticalSplitter")->set(0.75f);
    proc.process();
    EXPECT_EQ(sources[0].requested, size2_t(5, 5));
    EXPECT_EQ(out.getData()->readPixel({4, 1}, LayerType::Picking).r, 1);
    EXPECT_EQ(out.getData()->readPixel({5, 1}, LayerType::Picking).r, 2);
    EXPECT_EQ(runtime->transferStats().renderPipelines, stats.renderPipelines);
    in.disconnectFrom(&sources[3].port);
    in.disconnectFrom(&sources[2].port);
    in.disconnectFrom(&sources[1].port);
    proc.process();
    EXPECT_EQ(out.getData()->readPixel({5, 1}, LayerType::Picking), dvec4(0));
    EXPECT_EQ(out.getData()->readPixel({5, 1}, LayerType::Depth).x, 1.0);
    EXPECT_EQ(out.getData()->readPixel({5, 1}, LayerType::Color).a, 255);
    EXPECT_EQ(runtime->transferStats().downloads, 0);
}

TEST_F(WebGPUViews, RejectInvalidViewport) {
    Image image{size2_t{7, 5}};
    auto& dst = image.getEditableRepresentation<ImageWebGPU>()->editableLayer(LayerType::Color);
    const auto draw = [&](uvec4 bounds) {
        render({dst}, {.label = "bounds", .shader = {}, .viewport = bounds});
    };
    EXPECT_THROW(draw({0, 0, 0, 1}), Exception);
    EXPECT_THROW(draw({0, 4, 1, 2}), Exception);
    EXPECT_THROW(draw({1, 1, std::numeric_limits<uint32_t>::max(), 1}), Exception);
}

}  // namespace
}  // namespace inviwo::webgpu
