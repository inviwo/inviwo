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
#include <inviwo/core/interaction/events/pickingevent.h>
#include <inviwo/core/interaction/events/resizeevent.h>
#include <inviwo/core/interaction/events/touchevent.h>
#include <inviwo/core/interaction/pickingaction.h>
#include <inviwo/core/interaction/pickingmanager.h>
#include <inviwo/core/datastructures/datasequence.h>
#include <inviwo/core/ports/dataoutport.h>
#include <inviwo/core/processors/processorutils.h>

#include <array>
#include <limits>
#include <vector>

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
        if (const auto* e = event->getAs<ResizeEvent>()) {
            requested = e->size();
            ++resizeCount;
        }
        if (const auto* e = event->getAs<MouseEvent>()) {
            canvas = e->canvasSize();
            pos = e->pos();
            if (consume) event->markAsUsed();
        }
        if (const auto* e = event->getAs<TouchEvent>()) {
            touches.clear();
            for (const auto& p : e->touchPoints()) touches.push_back(p.id());
            if (consume) event->markAsUsed();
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
    int resizeCount = 0;
    uvec2 canvas{0};
    dvec2 pos{0};
    bool consume = true;
    std::vector<int> touches;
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

TEST_F(WebGPUViews, RowSortingAndConnections) {
    Source a, b, c;
    a.setIdentifier("Delta");
    b.setIdentifier("Alpha");
    c.setIdentifier("Beta");
    a.fill(1);
    b.fill(2);
    c.fill(3);
    RowLayout proc{app.get()};
    proc.getProperty<SplitterProperty>("splitterSettings")->setChecked(false);
    auto& in = *proc.getInport("inport");
    auto& out = dynamic_cast<ImageOutport&>(*proc.getOutport("outport"));
    auto& order = *proc.getProperty<OptionProperty<layout::Sorting>>("sorting");
    in.connectTo(&a.port);
    in.connectTo(&b.port);
    ImageInport sink{"sink"};
    ResizeEvent resize{{121, 40}};
    out.propagateEvent(&resize, &sink);
    const auto id = [&](size_t x) {
        return out.getData()->readPixel({x, 20}, LayerType::Picking).r;
    };
    proc.process();
    EXPECT_EQ(a.requested, size2_t(61, 40));
    EXPECT_EQ(b.requested, size2_t(60, 40));
    EXPECT_EQ(id(20), 1);
    EXPECT_EQ(id(90), 2);
    order.setSelectedIdentifier("processorIdentifier");
    EXPECT_EQ(a.requested, size2_t(60, 40));
    EXPECT_EQ(b.requested, size2_t(61, 40));
    in.connectTo(&c.port);
    proc.process();
    EXPECT_EQ(id(20), 2);
    EXPECT_EQ(id(60), 3);
    EXPECT_EQ(id(100), 1);
    c.setIdentifier("Zulu");  // Added after the sorting mode was selected.
    proc.process();
    EXPECT_EQ(id(100), 3);
    a.setDisplayName("Center");
    b.setDisplayName("Right");
    c.setDisplayName("Left");
    order.setSelectedIdentifier("processorDisplayName");
    proc.process();
    EXPECT_EQ(id(20), 1);
    b.setDisplayName("Before");
    proc.process();
    EXPECT_EQ(id(20), 2);
    order.setSelectedIdentifier("processorXPosition");
    util::setPosition(&c, {-100, 0});
    proc.process();
    EXPECT_EQ(id(20), 3);
    in.disconnectFrom(&c.port);
    order.setSelectedIdentifier("connectionOrder");
    proc.getProperty<ButtonProperty>("splitEvenly")->pressButton();
    proc.process();
    EXPECT_EQ(id(20), 1);
    EXPECT_EQ(id(90), 2);
    auto& positions = *proc.getProperty<CompositeProperty>("verticalSplitters");
    positions.getProperty<DoubleProperty>("splitter0")->set(0.);
    EXPECT_FALSE(proc.isConnectionActive(&in, &a.port));
    EXPECT_EQ(a.requested, size2_t(1));
    EXPECT_EQ(b.requested, size2_t(121, 40));
    proc.process();
    EXPECT_EQ(id(60), 2);
    EXPECT_EQ(runtime->transferStats().downloads, 0);
}

TEST_F(WebGPUViews, GridGrowthAndSplitterPicking) {
    std::array<Source, 5> sources;
    GridLayout grid{app.get()};
    auto& in = *grid.getInport("inport");
    auto& out = dynamic_cast<ImageOutport&>(*grid.getOutport("outport"));
    auto& hs = *grid.getProperty<CompositeProperty>("horizontalSplitters");
    auto& vs = *grid.getProperty<CompositeProperty>("verticalSplitters");
    ImageInport sink{"sink"};
    ResizeEvent resize{{121, 101}};
    out.propagateEvent(&resize, &sink);
    for (size_t i = 0; i < 3; ++i) {
        sources[i].fill(static_cast<uint8_t>(i + 1));
        in.connectTo(&sources[i].port);
    }
    ASSERT_EQ(hs.size(), 1);
    ASSERT_EQ(vs.size(), 1);
    EXPECT_EQ(sources[0].requested, size2_t(61, 50));
    EXPECT_EQ(sources[1].requested, size2_t(61, 51));
    EXPECT_EQ(sources[2].requested, size2_t(60, 50));
    grid.process();
    const auto stats = runtime->transferStats();
    const auto pixel = [&](size_t x, size_t y, LayerType layer = LayerType::Picking) {
        return out.getData()->readPixel({x, y}, layer);
    };
    EXPECT_EQ(pixel(30, 75).x, 1);
    EXPECT_EQ(pixel(30, 25).x, 2);
    EXPECT_EQ(pixel(90, 75).x, 3);
    EXPECT_EQ(pixel(90, 25), dvec4(0));
    EXPECT_EQ(pixel(90, 25, LayerType::Color), dvec4(0));
    EXPECT_EQ(pixel(90, 25, LayerType::Depth).x, 1.0);
    const auto vertical = pixel(60, 22);
    const auto horizontal = pixel(15, 50);
    ASSERT_NE(vertical, horizontal);
    const auto drag = [&](dvec4 picked, dvec2 pos) {
        const auto id = PickingManager::colorToIndex(uvec3{picked});
        const auto* action = PickingManager::getPtr()->getPickingActionFromIndex(id);
        ASSERT_NE(action, nullptr);
        MouseEvent move{
            MouseButton::Left, MouseState::Move, MouseButton::Left, KeyModifiers{flags::empty}, pos,
            {121, 101}};
        PickingEvent event{action,
                           &move,
                           PickingState::Updated,
                           PickingPressState::Move,
                           PickingPressItem::Primary,
                           PickingHoverState::Move,
                           PickingPressItem::Primary,
                           id,
                           id,
                           id,
                           id,
                           {0, 0, 0},
                           {0, 0, 0}};
        grid.propagateEvent(&event, &out);
        EXPECT_TRUE(event.hasBeenUsed());
    };
    drag(vertical, {0.25, 0.1});
    drag(horizontal, {0.9, 0.75});
    EXPECT_EQ(vs.getProperty<DoubleProperty>("splitter0")->get(), 0.25);
    EXPECT_EQ(hs.getProperty<DoubleProperty>("splitter0")->get(), 0.25);
    EXPECT_EQ(sources[0].requested, size2_t(30, 25));
    grid.process();
    EXPECT_EQ(pixel(30, 40), vertical);
    EXPECT_EQ(pixel(10, 75), horizontal);
    EXPECT_EQ(runtime->transferStats().renderPipelines, stats.renderPipelines);
    for (size_t i = 3; i < sources.size(); ++i) {
        sources[i].fill(static_cast<uint8_t>(i + 1));
        in.connectTo(&sources[i].port);
    }
    ASSERT_EQ(hs.size(), 2);
    ASSERT_EQ(vs.size(), 2);
    grid.process();
    EXPECT_NE(pixel(40, 50), pixel(80, 50));
    EXPECT_NE(pixel(20, 33), pixel(20, 67));
    EXPECT_EQ(pixel(60, 50).x, 5);
    EXPECT_EQ(pixel(100, 50), dvec4(0));
    in.disconnectFrom(&sources[4].port);
    EXPECT_FALSE(hs[1]->getVisible());
    EXPECT_FALSE(vs[1]->getVisible());
    EXPECT_EQ(runtime->transferStats().downloads, 0);
}

TEST_F(WebGPUViews, ColumnSequenceAndPointerRouting) {
    Source first, second, owner;
    auto sequence = std::make_shared<DataSequence<Image>>();
    sequence->push_back(first.fill(1));
    sequence->push_back(second.fill(2));
    DataOutport<DataSequence<Image>> port{"sequence"};
    owner.addPort(port);
    port.setData(sequence);
    port.setValid();
    ColumnLayout proc{app.get()};
    auto& mode = *proc.getProperty<OptionProperty<layout::InputMode>>("inputMode");
    mode.setSelectedIdentifier("sequence");
    auto& in = *proc.getInport("inport");
    in.connectTo(&port);
    auto& out = dynamic_cast<ImageOutport&>(*proc.getOutport("outport"));
    ImageInport sink{"sink"};
    ResizeEvent resize{{64, 81}};
    out.propagateEvent(&resize, &sink);
    proc.process();
    EXPECT_EQ(owner.requested, size2_t(64, 41));
    const auto result = out.getData();
    EXPECT_EQ(result->readPixel({32, 60}, LayerType::Picking).r, 1);
    EXPECT_EQ(result->readPixel({32, 20}, LayerType::Picking).r, 2);
    // Square frames are centered in the wider cells.
    EXPECT_EQ(result->readPixel({0, 60}, LayerType::Color), dvec4(0));
    MouseEvent move{MouseButton::None,          MouseState::Move, MouseButtons{flags::empty},
                    KeyModifiers{flags::empty}, {0.5, 0.25},      {64, 81}};
    proc.propagateEvent(&move, &out);
    EXPECT_TRUE(move.hasBeenUsed());
    EXPECT_EQ(owner.canvas, uvec2(64, 41));
    EXPECT_EQ(owner.pos, dvec2(31.5, 20));
    in.disconnectFrom(&port);
    mode.setSelectedIdentifier("multi");
    proc.getInport("inport")->connectTo(&first.port);
    proc.process();
    EXPECT_EQ(first.requested, size2_t(64, 81));
    EXPECT_EQ(out.getData()->readPixel({32, 40}, LayerType::Picking).r, 1);
    EXPECT_EQ(runtime->transferStats().downloads, 0);
    owner.removePort(&port);
}

TEST_F(WebGPUViews, SplitImagesAndDrag) {
    Source a, b;
    a.fill(1)->getColorLayer()->setInterpolation(InterpolationType::Nearest);
    b.fill(2)->getColorLayer()->setInterpolation(InterpolationType::Nearest);
    SplitImage split{app.get()};
    split.getInport("inputA")->connectTo(&a.port);
    split.getInport("inputB")->connectTo(&b.port);
    auto& out = dynamic_cast<ImageOutport&>(*split.getOutport("outport"));
    ImageInport sink{"sink"};
    ResizeEvent resize{{64, 32}};
    out.propagateEvent(&resize, &sink);
    EXPECT_EQ(a.requested, size2_t(64, 32));
    EXPECT_EQ(b.requested, size2_t(64, 32));
    auto& handle = *split.getProperty<SplitterProperty>("handlebarWidget");
    auto& position = *split.getProperty<FloatProperty>("splitPosition");
    auto& dir = *split.getProperty<OptionProperty<splitter::Direction>>("splitDirection");
    position.set(0.75f);
    split.process();
    const auto stats = runtime->transferStats();
    const auto idAt = [&](size_t x, size_t y) {
        return out.getData()->readPixel({x, y}, LayerType::Picking);
    };
    // Both halves sample the full grid, including at a noncentral split.
    EXPECT_EQ(idAt(30, 10), dvec4(1, 0, 3, 255));
    EXPECT_EQ(idAt(60, 10), dvec4(2, 1, 3, 255));
    const auto picked = idAt(48, 16);
    const auto id = PickingManager::colorToIndex(uvec3{picked});
    ASSERT_NE(id, 0);
    const auto* action = PickingManager::getPtr()->getPickingActionFromIndex(id);
    ASSERT_NE(action, nullptr);
    EXPECT_EQ(out.getData()->readPixel({48, 16}, LayerType::Depth).x, 0.5);
    const auto send = [&](InteractionEvent& input, PickingState state) {
        PickingEvent event{action,
                           &input,
                           state,
                           PickingPressState::Move,
                           PickingPressItem::Primary,
                           PickingHoverState::Move,
                           PickingPressItem::Primary,
                           id,
                           id,
                           id,
                           id,
                           {0, 0, 0},
                           {0, 0, 0}};
        split.propagateEvent(&event, &out);
        return event.hasBeenUsed();
    };
    MouseEvent drag{MouseButton::Left,          MouseState::Move, MouseButton::Left,
                    KeyModifiers{flags::empty}, {0.25, 0.5},      {64, 32}};
    send(drag, PickingState::Started);
    EXPECT_TRUE(send(drag, PickingState::Updated));
    EXPECT_EQ(position.get(), 0.25f);
    split.process();
    EXPECT_EQ(idAt(16, 16), picked);
    EXPECT_EQ(out.getData()->readPixel({34, 16}, LayerType::Color).r, 255);
    send(drag, PickingState::Finished);
    dir.setSelectedIdentifier("horizontal");
    handle.style_.setSelectedValue(splitter::Style::Divider);
    split.process();
    EXPECT_EQ(idAt(32, 24), picked);
    TouchDevice device;
    TouchEvent touch{
        {TouchPoint{1, TouchState::Updated, {0.5, 0.25}, {0.5, 0.75}, {0.5, 0.75}, {64, 32}, 1}},
        &device,
        KeyModifiers{flags::empty}};
    EXPECT_TRUE(send(touch, PickingState::Updated));
    EXPECT_EQ(position.get(), 0.75f);
    handle.style_.setSelectedValue(splitter::Style::Line);
    split.process();
    EXPECT_EQ(idAt(32, 8), picked);
    handle.style_.setSelectedValue(splitter::Style::Invisible);
    split.process();
    EXPECT_EQ(idAt(32, 8), picked);
    EXPECT_EQ(out.getData()->readPixel({32, 8}, LayerType::Color).b, 1);
    handle.setChecked(false);
    split.process();
    EXPECT_EQ(idAt(32, 7), dvec4(2, 1, 3, 255));
    EXPECT_EQ(idAt(32, 8), dvec4(1, 1, 3, 255));
    EXPECT_EQ(runtime->transferStats().renderPipelines, stats.renderPipelines);
    position.set(0.f);
    split.process();
    EXPECT_EQ(idAt(0, 31).x, 2);
    split.getInport("inputB")->disconnectFrom(&b.port);
    split.process();
    EXPECT_EQ(idAt(0, 31), dvec4(0));
    EXPECT_EQ(out.getData()->readPixel({0, 31}, LayerType::Depth).x, 1.0);
    EXPECT_EQ(runtime->transferStats().downloads, 0);
}

TEST_F(WebGPUViews, OverlayBorderClippingAndEvents) {
    Source main, inset;
    auto image = main.fill(1);
    auto overlay = inset.fill(8);
    const std::array<vec4, 4> colors{vec4{1, 0, 0, 0}, vec4{0, 1, 0, 1}, vec4{0, 0, 1, 0.5f},
                                     vec4{1, 1, 0, 1}};
    overlay->getColorLayer()->getEditableRepresentation<LayerWebGPU>()->upload(
        std::as_bytes(std::span{colors}));
    ImageOverlay proc{app.get()};
    proc.getInport("inport")->connectTo(&main.port);
    proc.getInport("overlay")->connectTo(&inset.port);
    auto& out = dynamic_cast<ImageOutport&>(*proc.getOutport("outport"));
    ImageInport sink{"sink"};
    ResizeEvent resize{{8, 8}};
    out.propagateEvent(&resize, &sink);
    auto& config = *proc.getProperty<ImageOverlayProperty>("overlay");
    config.getProperty<FloatVec2Property>("position")->set(vec2{0.5f});
    config.getProperty<FloatVec2Property>("size")->set(vec2{0.25f});
    auto& mode = *config.getProperty<OptionProperty<ImageOverlayProperty::BlendMode>>("blendMode");
    auto& border = *proc.getProperty<BoolCompositeProperty>("border");
    border.getProperty<IntProperty>("borderWidth")->set(1);
    proc.process();
    ASSERT_EQ(config.getViewport(), ivec4(3, 3, 2, 2));
    EXPECT_EQ(main.requested, size2_t(8));
    EXPECT_EQ(inset.requested, size2_t(2));
    // A canvas replays its current size when a new connection is made farther
    // upstream. The new branch still needs the inset dimensions.
    const auto previous = inset.resizeCount;
    ResizeEvent replay{{8, 8}};
    out.propagateEvent(&replay, &sink);
    EXPECT_EQ(inset.resizeCount, previous + 1);
    EXPECT_EQ(inset.requested, size2_t(2));
    proc.process();
    const auto requests = inset.resizeCount;
    const auto pixel = [&](size_t x, size_t y, LayerType layer) {
        return out.getData()->readPixel({x, y}, layer);
    };
    EXPECT_EQ(pixel(2, 3, LayerType::Color), dvec4(0, 0, 0, 255));
    EXPECT_EQ(pixel(2, 3, LayerType::Picking), dvec4(0));
    EXPECT_EQ(pixel(2, 3, LayerType::Depth).r, 1.0);
    // A fully transparent source leaves all three underlying values untouched.
    EXPECT_EQ(pixel(3, 3, LayerType::Picking).r, 1);
    EXPECT_EQ(pixel(3, 3, LayerType::Depth).r, 1.0 / 16);
    EXPECT_EQ(pixel(4, 3, LayerType::Color), dvec4(0, 255, 0, 255));
    EXPECT_EQ(pixel(4, 3, LayerType::Picking), dvec4(8, 1, 3, 255));
    EXPECT_EQ(pixel(4, 3, LayerType::Depth).r, 9.0 / 16);
    EXPECT_NEAR(pixel(3, 4, LayerType::Color).b, 128, 1);
    EXPECT_EQ(pixel(3, 4, LayerType::Picking), dvec4(8, 2, 3, 255));
    mode.setSelectedIdentifier("replace");
    proc.process();
    EXPECT_EQ(pixel(3, 3, LayerType::Color), dvec4(255, 0, 0, 0));
    EXPECT_EQ(pixel(3, 3, LayerType::Picking).r, 8);
    EXPECT_EQ(pixel(3, 3, LayerType::Depth).r, 0.5);

    const auto move = [&](dvec2 p) {
        MouseEvent event{MouseButton::None,          MouseState::Move, MouseButtons{flags::empty},
                         KeyModifiers{flags::empty}, p / 7.0,          {8, 8}};
        main.canvas = inset.canvas = uvec2{0};
        proc.propagateEvent(&event, &out);
    };
    move({4, 3});
    EXPECT_EQ(main.canvas, uvec2(8));
    EXPECT_EQ(inset.canvas, uvec2(0));
    proc.getProperty<BoolProperty>("overlayInteraction")->set(true);
    move({4, 3});
    EXPECT_EQ(main.canvas, uvec2(0));
    EXPECT_EQ(inset.pos, dvec2(1, 0));
    EXPECT_EQ(inset.canvas, uvec2(2));
    inset.consume = false;
    move({3, 3});
    EXPECT_EQ(main.canvas, uvec2(0));
    // One finger is in the inset and one is in the main view. Only the latter
    // reaches the main input even when the inset does not act on its touch.
    TouchDevice device;
    TouchEvent touches{{TouchPoint{1, TouchState::Started, {0.5, 0.5}, {}, {}, {8, 8}, 1},
                        TouchPoint{2, TouchState::Started, {0, 0}, {}, {}, {8, 8}, 1}},
                       &device,
                       KeyModifiers{flags::empty}};
    proc.propagateEvent(&touches, &out);
    EXPECT_EQ(inset.touches, std::vector<int>({1}));
    EXPECT_EQ(main.touches, std::vector<int>({2}));
    proc.getProperty<BoolProperty>("passTroughEvent")->set(true);
    move({3, 3});
    EXPECT_EQ(main.canvas, uvec2(8));
    EXPECT_EQ(inset.canvas, uvec2(2));
    border.setChecked(false);
    config.getProperty<FloatVec2Property>("position")->set({0.f, 0.f});
    proc.process();
    ASSERT_EQ(config.getViewport(), ivec4(-1, 7, 2, 2));
    EXPECT_EQ(inset.resizeCount, requests);
    EXPECT_EQ(pixel(0, 7, LayerType::Color), dvec4(0, 255, 0, 255));
    EXPECT_EQ(pixel(0, 7, LayerType::Picking), dvec4(8, 1, 3, 255));
    EXPECT_EQ(pixel(1, 7, LayerType::Picking).r, 1);
    move({0, 7});
    EXPECT_EQ(inset.pos, dvec2(1, 0));
    using Positioning = OptionProperty<ImageOverlayProperty::Positioning>;
    config.getProperty<Positioning>("positioningMode")->setSelectedIdentifier("absolute");
    config.getProperty<Positioning>("sizeMode")->setSelectedIdentifier("absolute");
    config.getProperty<IntVec2Property>("absoluteSize")->set({4, 2});
    config.getProperty<IntVec2Property>("absolutePos")->set({30, 30});
    EXPECT_EQ(inset.requested, size2_t(4, 2));
    proc.process();
    EXPECT_EQ(pixel(0, 7, LayerType::Picking).r, 1);
    proc.getProperty<BoolProperty>("enabled")->set(false);
    proc.process();
    EXPECT_EQ(out.getData(), image);
    proc.getProperty<BoolProperty>("enabled")->set(true);
    proc.process();
    EXPECT_EQ(out.getDimensions(), size2_t(8));
    EXPECT_EQ(image->getDimensions(), size2_t(2));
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
