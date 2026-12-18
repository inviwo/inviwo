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
#include <inviwo/basewebgpu/processors/imageprocessors.h>
#include <inviwo/webgpu/image/imagewebgpu.h>
#include <inviwo/webgpu/image/layerwebgpu.h>
#include <inviwo/webgpu/rendering/renderpass.h>
#include <inviwo/webgpu/volume/volumewebgpu.h>
#include <inviwo/core/datastructures/image/image.h>
#include <inviwo/core/datastructures/image/layer.h>
#include <inviwo/core/datastructures/volume/volume.h>
#include <inviwo/core/datastructures/volume/volumeram.h>
#include <inviwo/core/interaction/events/mouseevent.h>
#include <inviwo/core/interaction/events/resizeevent.h>
#include <inviwo/core/interaction/events/wheelevent.h>
#include <inviwo/core/io/tempfilehandle.h>
#include <modules/base/processors/volumecreator.h>

#ifdef IVW_TEST_WEBGPU_PNG
#include <inviwo/png/pngwriter.h>
#endif

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <iostream>
#include <thread>

namespace inviwo::webgpu {

namespace {

using WebGPUImage = WebGPUFixture;

ImageOutport& output(Processor& proc, std::string_view name = "outport") {
    return dynamic_cast<ImageOutport&>(*proc.getOutport(name));
}

TEST_F(WebGPUImage, ClearAndVertexPasses) {
    RedGreenProcessor clears{app.get()};
    clears.process();
    EXPECT_EQ(output(clears, "outportRed").getData()->readPixel({0, 0}, LayerType::Color),
              dvec4(255, 0, 0, 255));
    EXPECT_EQ(output(clears, "outportGreen").getData()->readPixel({0, 0}, LayerType::Color),
              dvec4(0, 255, 0, 255));

    FirstIVWProcessor first{app.get()};
    output(first).setDimensions({32, 32});
    first.process();
    const auto image = output(first).getData();
    EXPECT_EQ(image->readPixel({1, 30}, LayerType::Color), dvec4(255));
    EXPECT_EQ(image->readPixel({1, 0}, LayerType::Color), dvec4(0, 255, 0, 255));
    EXPECT_EQ(image->readPixel({16, 16}, LayerType::Depth).x, 1);
    EXPECT_EQ(image->readPixel({16, 16}, LayerType::Picking), dvec4(0));
    const auto stats = runtime->transferStats();
    first.process();
    EXPECT_EQ(runtime->transferStats().renderPipelines, stats.renderPipelines);
    EXPECT_EQ(runtime->transferStats().uploads, stats.uploads);
}

TEST_F(WebGPUImage, InvertPreservesAuxiliaryLayers) {
    constexpr size2_t dims{5, 3};
    auto image = std::make_shared<Image>(dims);
    image->addColorLayer(std::make_shared<Layer>(dims, DataUInt16::get()));
    auto& gpu = *image->getEditableRepresentation<ImageWebGPU>();
    const auto set = [](LayerWebGPU& layer, auto value) {
        std::array<decltype(value), 15> pixels;
        pixels.fill(value);
        layer.upload(std::as_bytes(std::span{pixels}));
    };
    set(gpu.editableLayer(LayerType::Color), glm::u8vec4{10, 42, 128, 200});
    set(gpu.editableLayer(LayerType::Color, 1), uint16_t{5000});
    set(gpu.editableLayer(LayerType::Depth), 0.375f);
    set(gpu.editableLayer(LayerType::Picking), glm::u8vec4{1, 2, 3, 255});
    ImageOutport source{"source"};
    source.setData(image);
    source.setValid();
    ImageInvert invert{app.get()};
    invert.getInport("inputImage")->connectTo(&source);
    invert.process();
    auto& port = output(invert, "outputImage");
    port.setValid();
    const auto result = port.getData();
    ASSERT_EQ(result->getDimensions(), dims);
    EXPECT_EQ(result->readPixel({4, 2}, LayerType::Color), dvec4(245, 213, 127, 200));
    Background bg{app.get()};
    bg.getInport("inport")->connectTo(&port);
    bg.process();
    const auto composited = output(bg).getData();
    for (const auto& test : {result, composited}) {
        EXPECT_EQ(test->readPixel({4, 2}, LayerType::Color, 1).x, 5000);
        EXPECT_EQ(test->readPixel({4, 2}, LayerType::Depth).x, 0.375);
        EXPECT_EQ(test->readPixel({4, 2}, LayerType::Picking), dvec4(1, 2, 3, 255));
    }
    EXPECT_EQ(composited->readPixel({4, 2}, LayerType::Color), dvec4(255, 255, 182, 255));
    EXPECT_EQ(runtime->transferStats().downloads, 0);

    LayerOutport layer{"sourceLayer"};
    layer.setData(std::shared_ptr<Layer>{image, image->getColorLayer()});
    layer.setValid();
    LayerInvert filter{app.get()};
    filter.getInport("inport")->connectTo(&layer);
    auto& out = dynamic_cast<LayerOutport&>(*filter.getOutport("outport"));
    filter.process();
    ASSERT_NE(out.getData(), layer.getData());
    filter.getProperty<BoolProperty>("enabled")->set(false);
    filter.process();
    EXPECT_EQ(out.getData(), layer.getData());
}

TEST_F(WebGPUImage, BackgroundStyles) {
    Background bg{app.get()};
    auto& port = output(bg);
    port.setDimensions({20, 20});
    auto* style = bg.getProperty<OptionPropertyInt>("backgroundStyle");
    for (int i = 0; i < 5; ++i) {
        style->setSelectedIndex(i);
        bg.process();
        auto pixel = [&](size_t x, size_t y) {
            return port.getData()->readPixel({x, y}, LayerType::Color).r;
        };
        if (i == 0) EXPECT_LT(pixel(0, 0), pixel(0, 19));
        if (i == 1) EXPECT_LT(pixel(0, 0), pixel(19, 0));
        if (i == 2) EXPECT_GT(pixel(10, 10), pixel(19, 19));
        if (i == 3) EXPECT_EQ(pixel(0, 0), 255);
        if (i == 4) EXPECT_NE(pixel(0, 0), pixel(0, 19));
    }
    EXPECT_EQ(runtime->transferStats().renderPipelines, 1);
}

TEST_F(WebGPUImage, SliceAxesAndChannel) {
    auto field = std::make_shared<Volume>(size3_t{5, 3, 2}, DataVec2UInt8::get());
    auto* data =
        static_cast<glm::u8vec2*>(field->getEditableRepresentation<VolumeRAM>()->getData());
    for (size_t i = 0; i < 30; ++i) data[i] = {0, static_cast<uint8_t>(i + 1)};
    VolumeOutport source{"field"};
    source.setData(field);
    source.setValid();
    VolumeSlice slice{app.get()};
    slice.getInport("volume")->connectTo(&source);
    slice.getProperty<IntProperty>("channel")->set(1);
    for (int i = 0; i < 3; ++i) {
        slice.getProperty<OptionPropertyInt>("sliceAxis")->setSelectedIndex(i);
        slice.getProperty<IntProperty>(std::array{"sliceX", "sliceY", "sliceZ"}[i])->set(1);
        auto& port = output(slice);
        const auto dims = field->getDimensions();
        port.setDimensions({dims[(i + 1) % 3], dims[(i + 2) % 3]});
        slice.process();
        const auto result = port.getData();
        EXPECT_EQ(result->readPixel({0, 0}, LayerType::Color).r, 1);
        const auto expected = std::array{26, 20, 15}[i];
        EXPECT_EQ(result->readPixel(result->getDimensions() - size2_t{1}, LayerType::Color).r,
                  expected);
    }
    EXPECT_EQ(runtime->transferStats().downloads, 0);
}

std::shared_ptr<Volume> numberedVoxels() {
    auto volume = std::make_shared<Volume>(size3_t{5, 3, 2}, DataUInt8::get());
    auto* data = static_cast<uint8_t*>(volume->getEditableRepresentation<VolumeRAM>()->getData());
    for (size_t i = 0; i < 30; ++i) data[i] = static_cast<uint8_t>(i + 1);
    return volume;
}

TEST_F(WebGPUImage, SliceOrientationAndSelection) {
    VolumeCreator owner;
    auto& source = dynamic_cast<VolumeOutport&>(*owner.getOutport("volume"));
    source.setData(numberedVoxels());
    source.setValid();
    const auto dims = source.getData()->getDimensions();
    VolumeSlice slice{app.get()};
    slice.getInport("volume")->connectTo(&source);
    auto& transform = *slice.getProperty<CompositeProperty>("trafoGroup");
    auto& selection = *slice.getProperty<CompositeProperty>("pickGroup");
    auto& enabled = *selection.getProperty<BoolProperty>("posPicking");
    const std::array indices{slice.getProperty<IntProperty>("sliceX"),
                             slice.getProperty<IntProperty>("sliceY"),
                             slice.getProperty<IntProperty>("sliceZ")};
    constexpr uvec2 size{13, 9};
    auto& port = output(slice);
    port.setDimensions(size);
    const auto press = [&](uvec2 pixel) {
        MouseEvent event{MouseButton::Left,
                         MouseState::Press,
                         MouseButton::Left,
                         KeyModifiers{flags::empty},
                         dvec2{pixel} / dvec2{size - 1u},
                         size};
        slice.propagateEvent(&event, &port);
        return event.hasBeenUsed();
    };
    EXPECT_FALSE(press({0, 0}));
    enabled.set(true);
    selection.getProperty<BoolProperty>("showIndicator")->set(false);
    slice.getProperty<BoolProperty>("handleEvents")->set(false);
    EXPECT_FALSE(press({0, 0}));
    slice.getProperty<BoolProperty>("handleEvents")->set(true);
    for (size_t axis = 0; axis < 3; ++axis) {
        SCOPED_TRACE(axis);
        slice.getProperty<OptionPropertyInt>("sliceAxis")->setSelectedIndex(axis);
        indices[axis]->set(2);
        for (size_t turn = 0; turn < 4; ++turn) {
            SCOPED_TRACE(turn);
            transform.getProperty<OptionPropertyInt>("rotation")->setSelectedIndex(turn);
            for (int flip = 0; flip < 4; ++flip) {
                SCOPED_TRACE(flip);
                transform.getProperty<BoolProperty>("flipHorizontal")->set(flip & 1);
                transform.getProperty<BoolProperty>("flipVertical")->set(flip & 2);
                slice.process();
                const auto image = port.getData();
                for (const auto pixel : {uvec2{0, 0}, uvec2{2, 7}, uvec2{6, 4}, size - 1u}) {
                    // Invert the requested display operations independently of the shader.
                    dvec2 uv = (dvec2{pixel} + 0.5) / dvec2{size};
                    if (flip & 1) uv.x = 1.0 - uv.x;
                    if (flip & 2) uv.y = 1.0 - uv.y;
                    for (size_t i = 0; i < turn; ++i) uv = {uv.y, 1.0 - uv.x};
                    size3_t voxel{1};
                    const auto u = (axis + 1) % 3;
                    const auto v = (axis + 2) % 3;
                    voxel[u] = static_cast<size_t>(uv.x * dims[u]);
                    voxel[v] = static_cast<size_t>(uv.y * dims[v]);
                    const auto value = 1 + voxel.x + 5 * (voxel.y + 3 * voxel.z);
                    EXPECT_EQ(image->readPixel(pixel, LayerType::Color).x, value);
                    ASSERT_TRUE(press(pixel));
                    for (size_t i = 0; i < 3; ++i) EXPECT_EQ(indices[i]->get(), voxel[i] + 1);
                }
            }
        }
    }
    EXPECT_EQ(runtime->transferStats().downloads, 0);
    EXPECT_EQ(runtime->transferStats().renderPipelines, 1);
}

TEST_F(WebGPUImage, SliceMarkerInResizedRow) {
    VolumeCreator owner;
    auto& source = dynamic_cast<VolumeOutport&>(*owner.getOutport("volume"));
    source.setData(numberedVoxels());
    source.setValid();
    VolumeSlice slice{app.get()};
    slice.getInport("volume")->connectTo(&source);
    slice.getProperty<OptionPropertyInt>("sliceAxis")->setSelectedIdentifier("z");
    slice.getProperty<IntProperty>("sliceZ")->set(2);
    auto& transform = *slice.getProperty<CompositeProperty>("trafoGroup");
    transform.getProperty<OptionPropertyInt>("rotation")->setSelectedIdentifier("90");
    transform.getProperty<BoolProperty>("flipVertical")->set(true);
    auto& selection = *slice.getProperty<CompositeProperty>("pickGroup");
    selection.getProperty<BoolProperty>("posPicking")->set(true);
    selection.getProperty<FloatProperty>("indicatorSize")->set(3.f);
    selection.getProperty<FloatVec4Property>("indicatorColor")->set({1, 0, 0, 1});
    FirstIVWProcessor left{app.get()};
    RowLayout row{app.get()};
    row.getInport("inport")->connectTo(&output(left));
    row.getInport("inport")->connectTo(&output(slice));
    auto& out = output(row);
    ImageInport sink{"sink"};
    for (const auto size : {size2_t{121, 35}, size2_t{151, 45}}) {
        ResizeEvent resize{size};
        out.propagateEvent(&resize, &sink);
        EXPECT_EQ(output(slice).getDimensions(), size2_t(size.x / 2, size.y));
        slice.process();
    }
    const auto warm = runtime->transferStats();
    const auto mouse = [&](MouseState state, dvec2 pixel) {
        MouseEvent event{MouseButton::Left,      state,
                         MouseButton::Left,      KeyModifiers{flags::empty},
                         pixel / dvec2{150, 44}, {151, 45}};
        row.propagateEvent(&event, &out);
        return event.hasBeenUsed();
    };
    // The right pane starts at x=76. Local (12,13) is the center of voxel (4,3,2).
    ASSERT_TRUE(mouse(MouseState::Press, {88, 13}));
    EXPECT_EQ(slice.getProperty<IntProperty>("sliceX")->get(), 4);
    EXPECT_EQ(slice.getProperty<IntProperty>("sliceY")->get(), 3);
    EXPECT_EQ(slice.getProperty<IntProperty>("sliceZ")->get(), 2);
    slice.process();
    const auto image = output(slice).getData();
    EXPECT_EQ(image->readPixel({12, 13}, LayerType::Color), dvec4(29, 29, 29, 255));
    EXPECT_EQ(image->readPixel({12, 0}, LayerType::Color), dvec4(255, 0, 0, 255));
    EXPECT_EQ(image->readPixel({15, 16}, LayerType::Color), dvec4(255, 0, 0, 255));
    EXPECT_EQ(image->readPixel({15, 16}, LayerType::Depth).x, 1.0);
    EXPECT_EQ(image->readPixel({15, 16}, LayerType::Picking), dvec4(0));
    // Keep the drag in its original pane and clamp outside positions to its edge.
    ASSERT_TRUE(mouse(MouseState::Move, {10, 44}));
    EXPECT_EQ(slice.getProperty<IntProperty>("sliceX")->get(), 1);
    EXPECT_EQ(slice.getProperty<IntProperty>("sliceY")->get(), 3);
    EXPECT_EQ(slice.getProperty<IntProperty>("sliceZ")->get(), 2);
    EXPECT_EQ(runtime->transferStats().downloads, 0);
    EXPECT_EQ(runtime->transferStats().renderPipelines, warm.renderPipelines);
}

TEST_F(WebGPUImage, SliceTransferFunction) {
    auto volume = std::make_shared<Volume>(size3_t{3, 2, 2}, DataVec2Float32::get());
    volume->dataMap.dataRange = {10, 20};
    std::array<vec2, 12> data;
    for (size_t i = 0; i < data.size(); ++i) data[i] = {7.f, 5.f + 10.f * (i % 3)};
    volume->getEditableRepresentation<VolumeWebGPU>()->upload(std::as_bytes(std::span{data}));
    VolumeOutport source{"field"};
    source.setData(volume);
    source.setValid();
    VolumeSlice slice{app.get()};
    slice.getInport("volume")->connectTo(&source);
    slice.getProperty<OptionPropertyInt>("sliceAxis")->setSelectedIdentifier("z");
    slice.getProperty<IntProperty>("sliceX")->set(2);
    slice.getProperty<IntProperty>("sliceY")->set(1);
    slice.getProperty<IntProperty>("sliceZ")->set(1);
    slice.getProperty<IntProperty>("channel")->set(1);
    auto& selection = *slice.getProperty<CompositeProperty>("pickGroup");
    selection.getProperty<BoolProperty>("posPicking")->set(true);
    selection.getProperty<BoolProperty>("showIndicator")->set(false);
    auto& query = *slice.getProperty<BoolCompositeProperty>("sampleQuery");
    query.setChecked(true);
    auto& group = *slice.getProperty<BoolCompositeProperty>("tfGroup");
    auto& tf = *group.getProperty<TransferFunctionProperty>("transferFunction");
    auto& offset = *group.getProperty<FloatProperty>("alphaOffset");
    EXPECT_FALSE(group.isChecked());
    tf.set(TransferFunction{
        {{.pos = 0.0, .color = {0, 0, 1, 0.125f}}, {.pos = 1.0, .color = {1, 0, 0, 0.875f}}}});
    auto& port = output(slice);
    port.setDimensions({15, 10});
    const auto pixel = [&](size_t x) {
        return port.getData()->readPixel({x, 2}, LayerType::Color);
    };
    const auto initial = runtime->transferStats();
    slice.process();
    ASSERT_EQ(query.getProperty<IntVec3Property>("samplePosition")->get(), ivec3(2, 1, 1));
    const auto gray = pixel(7);
    EXPECT_NEAR(gray.x, 127.5, 0.5);
    EXPECT_EQ(gray, dvec4(gray.x, gray.x, gray.x, 255));
    EXPECT_EQ(runtime->transferStats().uploads, initial.uploads);

    group.setChecked(true);
    slice.process();
    EXPECT_EQ(pixel(0), dvec4(0, 0, 255, 32));
    EXPECT_EQ(pixel(14), dvec4(255, 0, 0, 223));
    const auto mid = pixel(7);
    EXPECT_NEAR(mid.r, 127.5, 0.5);
    EXPECT_NEAR(mid.b, 127.5, 0.5);
    EXPECT_NEAR(mid.a, 127.5, 0.5);
    const auto warm = runtime->transferStats();
    EXPECT_EQ(warm.uploads - initial.uploads, 1);
    EXPECT_EQ(warm.renderPipelines - initial.renderPipelines, 2);

    offset.set(0.25f);
    slice.process();
    EXPECT_EQ(pixel(0), dvec4(0, 0, 255, 96));
    EXPECT_EQ(pixel(7), dvec4(mid.r, 0, mid.b, 191));
    EXPECT_EQ(pixel(14), dvec4(255, 0, 0, 255));
    EXPECT_EQ(runtime->transferStats().uploads, warm.uploads);

    tf.set(TransferFunction{{{.pos = 0.5, .color = {0, 1, 0, 0}}}});
    selection.getProperty<BoolProperty>("showIndicator")->set(true);
    selection.getProperty<FloatProperty>("indicatorSize")->set(2);
    selection.getProperty<FloatVec4Property>("indicatorColor")->set({1, 0, 1, 1});
    slice.process();
    EXPECT_EQ(pixel(7), dvec4(0, 255, 0, 64));
    EXPECT_EQ(pixel(9), dvec4(255, 0, 255, 255));
    EXPECT_EQ(port.getData()->readPixel({9, 2}, LayerType::Depth).x, 1);
    EXPECT_EQ(port.getData()->readPixel({9, 2}, LayerType::Picking), dvec4(0));
    group.setChecked(false);
    slice.process();
    EXPECT_EQ(pixel(7), gray);
    group.setChecked(true);
    slice.process();
    EXPECT_EQ(pixel(7), dvec4(0, 255, 0, 64));
    EXPECT_EQ(query.getProperty<FloatVec4Property>("volumeSample")->get(), vec4(7, 15, 0, 0));
    EXPECT_EQ(runtime->transferStats().voxelReadbacks, 1);
    EXPECT_EQ(runtime->transferStats().uploads, warm.uploads + 1);
    EXPECT_EQ(runtime->transferStats().renderPipelines, warm.renderPipelines);
    EXPECT_EQ(runtime->transferStats().downloads, 0);
    EXPECT_FALSE(volume->hasRepresentation<VolumeRAM>());
}

TEST_F(WebGPUImage, SliceHoverQuery) {
    auto volume = std::make_shared<Volume>(size3_t{5, 3, 2}, DataVec3UInt8::get());
    volume->dataMap.dataRange = {10, 200};
    std::array<glm::u8vec3, 30> data;
    for (size_t i = 0; i < data.size(); ++i) data[i] = {i + 1, 128, 255};
    volume->getEditableRepresentation<VolumeWebGPU>()->upload(std::as_bytes(std::span{data}));
    VolumeCreator owner;
    auto& source = dynamic_cast<VolumeOutport&>(*owner.getOutport("volume"));
    source.setData(volume);
    source.setValid();
    VolumeSlice slice{app.get()};
    slice.getInport("volume")->connectTo(&source);
    slice.getProperty<OptionPropertyInt>("sliceAxis")->setSelectedIdentifier("z");
    slice.getProperty<IntProperty>("sliceZ")->set(2);
    slice.getProperty<IntProperty>("channel")->set(1);
    auto& transform = *slice.getProperty<CompositeProperty>("trafoGroup");
    transform.getProperty<OptionPropertyInt>("rotation")->setSelectedIdentifier("90");
    transform.getProperty<BoolProperty>("flipVertical")->set(true);
    auto& query = *slice.getProperty<BoolCompositeProperty>("sampleQuery");
    auto& index = *query.getProperty<IntVec3Property>("samplePosition");
    auto& raw = *query.getProperty<FloatVec4Property>("volumeSample");
    auto& normalized = *query.getProperty<FloatVec4Property>("normalizedSample");
    EXPECT_TRUE(index.getReadOnly() && raw.getReadOnly() && normalized.getReadOnly());
    EXPECT_EQ(raw.getSerializationMode(), PropertySerializationMode::None);
    EXPECT_EQ(normalized.getSerializationMode(), PropertySerializationMode::None);
    EXPECT_EQ(index.getSerializationMode(), PropertySerializationMode::None);
    auto& port = output(slice);
    port.setDimensions({75, 45});
    const auto hover = [&](dvec2 pixel) {
        MouseEvent event{MouseButton::None,          MouseState::Move,
                         MouseButtons{flags::empty}, KeyModifiers{flags::empty},
                         pixel / dvec2{74, 44},      {75, 45}};
        slice.propagateEvent(&event, &port);
        return event.hasBeenUsed();
    };
    slice.process();
    EXPECT_FALSE(query.isChecked());
    EXPECT_FALSE(hover({12, 13}));
    query.setChecked(true);
    slice.process();
    const auto warm = runtime->transferStats();
    EXPECT_EQ(warm.voxelReadbacks, 0);
    EXPECT_TRUE(hover({12, 13}));
    EXPECT_EQ(index.get(), ivec3(4, 3, 2));
    EXPECT_EQ(raw.get(), vec4(29, 128, 255, 0));
    EXPECT_EQ(normalized.get(), vec4(29, 128, 255, 0) / 255.f);
    // The display range and the selected display channel do not remap these values.
    EXPECT_TRUE(hover({13, 14}));
    EXPECT_EQ(runtime->transferStats().voxelReadbacks, 1);
    EXPECT_EQ(runtime->transferStats().voxelBytes, 3);
    EXPECT_EQ(runtime->transferStats().renderPasses, warm.renderPasses);
    EXPECT_EQ(runtime->transferStats().mappings, warm.mappings + 1);
    slice.getProperty<IntProperty>("sliceZ")->set(1);
    slice.process();
    EXPECT_EQ(index.get(), ivec3(4, 3, 1));
    EXPECT_EQ(raw.get().x, 14);
    EXPECT_EQ(runtime->transferStats().voxelReadbacks, 2);
    EXPECT_TRUE(hover({74, 44}));
    EXPECT_EQ(index.get(), ivec3(1));
    EXPECT_EQ(raw.get().x, 1);
    EXPECT_FALSE(hover({75, 44}));
    EXPECT_EQ(index.get(), ivec3(0));
    EXPECT_EQ(raw.get(), vec4(0));
    EXPECT_EQ(normalized.get(), vec4(0));
    slice.getProperty<BoolProperty>("handleEvents")->set(false);
    EXPECT_FALSE(hover({12, 13}));
    EXPECT_EQ(runtime->transferStats().voxelReadbacks, 3);
    EXPECT_EQ(runtime->transferStats().voxelBytes, 9);
    EXPECT_EQ(runtime->transferStats().downloads, 0);
    EXPECT_FALSE(volume->hasRepresentation<VolumeRAM>());
}

TEST_F(WebGPUImage, SliceSelectedQuery) {
    VolumeCreator owner;
    auto& source = dynamic_cast<VolumeOutport&>(*owner.getOutport("volume"));
    source.setData(numberedVoxels());
    source.setValid();
    VolumeSlice slice{app.get()};
    auto* in = slice.getInport("volume");
    in->connectTo(&source);
    auto& query = *slice.getProperty<BoolCompositeProperty>("sampleQuery");
    auto& index = *query.getProperty<IntVec3Property>("samplePosition");
    auto& raw = *query.getProperty<FloatVec4Property>("volumeSample");
    auto& picking = *slice.getProperty<CompositeProperty>("pickGroup");
    picking.getProperty<BoolProperty>("posPicking")->set(true);
    picking.getProperty<BoolProperty>("showIndicator")->set(false);
    slice.getProperty<IntProperty>("sliceX")->set(2);
    slice.getProperty<IntProperty>("sliceY")->set(3);
    slice.getProperty<IntProperty>("sliceZ")->set(1);
    query.setChecked(true);
    output(slice).setDimensions({30, 20});
    slice.process();
    EXPECT_EQ(index.get(), ivec3(2, 3, 1));
    EXPECT_EQ(raw.get(), vec4(12, 0, 0, 0));
    MouseEvent move{MouseButton::None,          MouseState::Move, MouseButtons{flags::empty},
                    KeyModifiers{flags::empty}, {0, 0},           {30, 20}};
    slice.propagateEvent(&move, &output(slice));
    EXPECT_FALSE(move.hasBeenUsed());
    slice.process();
    EXPECT_EQ(runtime->transferStats().voxelReadbacks, 1);
    MouseEvent press{
        MouseButton::Left, MouseState::Press, MouseButton::Left, KeyModifiers{flags::empty}, {0, 1},
        {30, 20}};
    slice.propagateEvent(&press, &output(slice));
    ASSERT_TRUE(press.hasBeenUsed());
    slice.process();
    EXPECT_EQ(index.get(), ivec3(2, 1, 2));
    EXPECT_EQ(raw.get().x, 17);
    query.setChecked(false);
    EXPECT_EQ(index.get(), ivec3(0));
    EXPECT_EQ(raw.get(), vec4(0));
    slice.process();
    EXPECT_EQ(runtime->transferStats().voxelReadbacks, 2);
    query.setChecked(true);
    slice.process();
    EXPECT_EQ(raw.get().x, 17);
    in->disconnectFrom(&source);
    EXPECT_EQ(index.get(), ivec3(0));
    EXPECT_EQ(runtime->transferStats().voxelReadbacks, 3);
    EXPECT_EQ(runtime->transferStats().downloads, 0);
}

TEST_F(WebGPUImage, ScrollSlice) {
    VolumeCreator owner;
    auto& source = dynamic_cast<VolumeOutport&>(*owner.getOutport("volume"));
    source.setData(std::make_shared<Volume>(size3_t{5, 3, 2}, DataUInt8::get()));
    source.setValid();
    VolumeSlice slice{app.get()};
    slice.getInport("volume")->connectTo(&source);
    const auto scroll = [&](double delta) {
        WheelEvent wheel;
        wheel.setDelta({0, delta});
        slice.propagateEvent(&wheel, &output(slice));
        return wheel.hasBeenUsed();
    };
    auto& x = *slice.getProperty<IntProperty>("sliceX");
    auto& y = *slice.getProperty<IntProperty>("sliceY");
    x.setMaxValue(5);
    x.set(2);
    y.setMaxValue(3);
    y.set(2);
    EXPECT_TRUE(scroll(0.5));
    EXPECT_EQ(x.get(), 2);
    EXPECT_TRUE(scroll(0.5));
    EXPECT_EQ(x.get(), 3);
    EXPECT_TRUE(scroll(10));
    EXPECT_EQ(x.get(), 5);
    EXPECT_TRUE(scroll(-10));
    EXPECT_EQ(x.get(), 1);
    EXPECT_TRUE(scroll(0.5));
    slice.getProperty<OptionPropertyInt>("sliceAxis")->setSelectedIndex(1);
    EXPECT_TRUE(scroll(0.5));
    EXPECT_EQ(y.get(), 2);
    EXPECT_TRUE(scroll(0.5));
    EXPECT_EQ(y.get(), 3);
    EXPECT_EQ(x.get(), 1);
    slice.getProperty<BoolProperty>("handleEvents")->set(false);
    EXPECT_FALSE(scroll(-1));
    EXPECT_EQ(y.get(), 3);
}

std::shared_ptr<const std::vector<Histogram1D>> waitForHistograms(
    const TransferFunctionProperty& tf, Runtime& runtime, InviwoApplication& app) {
    std::shared_ptr<const std::vector<Histogram1D>> result;
    const auto request = tf.data().calculateHistograms([&](auto h) { result = std::move(h); });
    EXPECT_EQ(request.progress, HistogramCache::Progress::Calculating);
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds{5};
    while (!result && std::chrono::steady_clock::now() < deadline) {
        runtime.info();
        app.processFront();
        std::this_thread::sleep_for(std::chrono::milliseconds{1});
    }
    return result;
}

TEST_F(WebGPUImage, SliceByteHistogram) {
    auto volume = std::make_shared<Volume>(size3_t{3, 2, 1}, DataUInt8::get());
    const std::array<uint8_t, 6> data{0, 1, 128, 128, 254, 255};
    volume->getEditableRepresentation<VolumeWebGPU>()->upload(std::as_bytes(std::span{data}));
    VolumeOutport source{"field"};
    source.setData(volume);
    source.setValid();
    VolumeSlice slice{app.get()};
    slice.getInport("volume")->connectTo(&source);
    auto& group = *slice.getProperty<BoolCompositeProperty>("tfGroup");
    const auto& tf = *group.getProperty<TransferFunctionProperty>("transferFunction");
    const auto result = waitForHistograms(tf, *runtime, *app);
    ASSERT_TRUE(result);
    ASSERT_EQ(result->size(), 1);
    const auto& h = result->front();
    ASSERT_EQ(h.counts.size(), 256);
    EXPECT_EQ(h.totalCounts, data.size());
    EXPECT_EQ(h.counts[0], 1);
    EXPECT_EQ(h.counts[1], 1);
    EXPECT_EQ(h.counts[128], 2);
    EXPECT_EQ(h.counts[254], 1);
    EXPECT_EQ(h.counts[255], 1);
    EXPECT_FALSE(volume->hasRepresentation<VolumeRAM>());
}

TEST_F(WebGPUImage, TransferFunctionHistogram) {
    auto volume = std::make_shared<Volume>(size3_t{3, 2, 1}, DataVec2Float32::get());
    volume->dataMap = DataMapper{dvec2{-1, 1}, dvec2{10, 20}};
    const std::array<vec2, 6> data{{{-2, 0}, {-1, 0}, {0, 0}, {1, 0}, {2, 1}, {0, 1}}};
    volume->getEditableRepresentation<VolumeWebGPU>()->upload(std::as_bytes(std::span{data}));
    VolumeOutport source{"field"};
    source.setData(volume);
    source.setValid();
    AnalyticVolumeRaycaster ray{app.get()};
    ray.getInport("volume")->connectTo(&source);
    const auto* tf = ray.getProperty<TransferFunctionProperty>("transferFunction");
    ASSERT_NE(tf, nullptr);
    EXPECT_EQ(tf->data().getDataMap(), &volume->dataMap);
    EXPECT_EQ(tf->getHistogramMode(), HistogramMode::All);
    const auto initial = runtime->transferStats();
    auto cancelled = tf->data().calculateHistograms([](auto) { FAIL() << "Stale TF callback"; });
    cancelled.handle.reset();
    const auto result = waitForHistograms(*tf, *runtime, *app);
    ASSERT_TRUE(result);
    ASSERT_EQ(result->size(), 2);
    const auto& x = result->at(0);
    const auto& y = result->at(1);
    ASSERT_EQ(x.counts.size(), 2048);
    EXPECT_EQ(x.totalCounts, data.size());
    EXPECT_EQ(x.underflow, 1);
    EXPECT_EQ(x.overflow, 1);
    EXPECT_EQ(x.counts.front(), 1);
    EXPECT_EQ(x.counts[1023], 2);
    EXPECT_EQ(x.counts.back(), 1);
    EXPECT_EQ(x.dataMap.valueRange, dvec2(10, 20));
    EXPECT_EQ(y.maxCount, 4);
    EXPECT_EQ(y.counts.at(1023), 4);
    EXPECT_EQ(y.counts.back(), 2);
    EXPECT_EQ(y.histStats.percentiles.at(100), 4.0);
    EXPECT_EQ(runtime->transferStats().downloads, initial.downloads);
    EXPECT_FALSE(volume->hasRepresentation<VolumeRAM>());
}

TEST_F(WebGPUImage, VolumeToImage) {
    constexpr size_t n = 64;
    constexpr size2_t viewport{384, 384};
    auto field = std::make_shared<Volume>(size3_t{n}, DataVec3Float32::get());
    field->setBasis(mat3{2.0f});
    field->setOffset(vec3{-1});
    auto* data = static_cast<vec3*>(field->getEditableRepresentation<VolumeRAM>()->getData());
    for (size_t z = 0; z < n; ++z) {
        for (size_t y = 0; y < n; ++y) {
            for (size_t x = 0; x < n; ++x) {
                const vec3 p = (vec3{x, y, z} + 0.5f) * (2.0f / n) - 1.0f;
                const auto ring = glm::length(vec2{p}) - 0.55f;
                const auto h = p.z + 0.24f * std::sin(p.x * 7.0f);
                const auto density = std::exp(-20.0f * (ring * ring + h * h));
                *data++ = vec3{-p.y, p.x, 0.2f} * density;
            }
        }
    }

    VolumeOutport source{"field"};
    source.setData(field);
    source.setValid();
    auto magnitude = app->getProcessorFactory()->createShared("org.inviwo.webgpu.VectorMagnitude");
    ASSERT_NE(magnitude, nullptr);
    magnitude->getInport("inputVolume")->connectTo(&source);
    auto& scalar = dynamic_cast<VolumeOutport&>(*magnitude->getOutport("outputVolume"));
    AnalyticVolumeRaycaster ray{app.get()};
    ray.getInport("volume")->connectTo(&scalar);
    auto& rays = output(ray);
    rays.setDimensions(viewport);
    Background bg{app.get()};
    bg.getInport("inport")->connectTo(&rays);
    bg.getProperty<FloatVec4Property>("bgColor1")->set({0.04f, 0.07f, 0.13f, 1});
    auto* camera = ray.getProperty<CameraProperty>("camera");
    auto* tf = ray.getProperty<TransferFunctionProperty>("transferFunction");
    tf->set(TransferFunction{{{.pos = 0.0, .color = {0, 0, 0, 0}},
                              {.pos = 0.1, .color = {0.05f, 0.3f, 1, 0}},
                              {.pos = 0.4, .color = {0.03f, 0.8f, 1, 0.04f}},
                              {.pos = 0.7, .color = {1, 0.2f, 0.02f, 0.1f}},
                              {.pos = 1.0, .color = {1, 0.95f, 0.5f, 0.7f}}}});
    using Clock = std::chrono::steady_clock;
    const auto start = Clock::now();
    magnitude->initializeResources();
    magnitude->process();
    scalar.setValid();
    camera->setLook({0.8, 1.3, 3.0}, {0, 0, 0}, {0, 1, 0});
    camera->setAspectRatio(1);
    const auto frame = [&]() {
        ray.process();
        rays.setValid();
        bg.process();
        const auto image = output(bg).getData();
        return image->readPixel({0, 0}, LayerType::Color);
    };
    EXPECT_EQ(frame(), dvec4(10, 18, 33, 255));
    const auto ms = [](auto time) {
        return std::chrono::duration<double, std::milli>(Clock::now() - time).count();
    };
    const auto first = ms(start);
    const auto initial = runtime->transferStats();
    EXPECT_EQ(initial.downloads, 0);
    EXPECT_EQ(initial.rangeBytes, 8);
    EXPECT_EQ(initial.renderPipelines, 2);
    ASSERT_EQ(output(bg).getData()->getDimensions(), viewport);
    EXPECT_EQ(output(bg).getData()->readPixel({0, 0}, LayerType::Depth).x, 1.0);
    EXPECT_LT(output(bg).getData()->readPixel({268, 192}, LayerType::Depth).x, 1.0);
    EXPECT_EQ(output(bg).getData()->readPixel({268, 192}, LayerType::Picking), dvec4(0));
    std::array<double, 20> times;
    for (size_t i = 0; i < times.size(); ++i) {
        camera->setLook({0.8 + 0.005 * i, 1.3, 3.0}, {0, 0, 0}, {0, 1, 0});
        const auto t = Clock::now();
        frame();
        times[i] = ms(t);
    }
    std::ranges::sort(times);
    const auto warm = runtime->transferStats();
    EXPECT_EQ(warm.downloads, 0);
    EXPECT_EQ(warm.uploads, initial.uploads);
    EXPECT_EQ(warm.renderPipelines, initial.renderPipelines);
    std::cout << "WebGPU volume and background [ms] first=" << first
              << " median=" << (times[9] + times[10]) * 0.5 << " p95=" << times[18]
              << " peakResidentBytes=" << warm.peakResidentBytes << '\n';
#ifdef IVW_TEST_WEBGPU_PNG
    const auto image = output(bg).getData();
    const auto png = PNGLayerWriter{}.writeDataToBuffer(image->getColorLayer(), "png");
    ASSERT_TRUE(png);
    ASSERT_GT(png->size(), 1024);
    EXPECT_EQ((*png)[0], 137);
    EXPECT_EQ(runtime->transferStats().downloads, 1);
    EXPECT_EQ(runtime->transferStats().downloadedBytes, viewport.x * viewport.y * 4);
    if (const auto* path = std::getenv("IVW_WEBGPU_TEST_PNG")) {
        std::ofstream file{path, std::ios::binary};
        file.write(reinterpret_cast<const char*>(png->data()),
                   static_cast<std::streamsize>(png->size()));
        EXPECT_TRUE(file.good());
    }
#endif
    tf->set(TransferFunction{
        {{.pos = 0.0, .color = {0, 0, 0, 0}}, {.pos = 1.0, .color = {0, 0, 0, 0}}}});
    frame();
    EXPECT_EQ(output(bg).getData()->readPixel({268, 192}, LayerType::Depth).x, 1.0);
    EXPECT_EQ(runtime->transferStats().uploads, warm.uploads + 1);
    EXPECT_EQ(runtime->transferStats().renderPipelines, initial.renderPipelines);
}

#ifdef IVW_TEST_WEBGPU_EXTERNAL
TEST_F(WebGPUImage, ShaderReloadAndRecovery) {
    RedGreenProcessor owner{app.get()};
    util::TempFileHandle file{"inviwo-webgpu-", ".wgsl"};
    ShaderSource shader{app.get(), owner, file.getFileName().string()};
    Image image{size2_t{2, 2}};
    auto& layer = image.getEditableRepresentation<ImageWebGPU>()->editableLayer(LayerType::Color);
    const auto draw = [&](std::string_view code) {
        std::rewind(file.getHandle());
        std::fwrite(code.data(), 1, code.size(), file.getHandle());
        std::fflush(file.getHandle());
        shader.fileChanged(file.getFileName());
        render({layer}, {.label = shader.label(), .shader = shader.source()});
    };
    constexpr std::string_view red =
        "@fragment fn fragment()->@location(0) vec4f {return vec4f(1,0,0,1);}";
    constexpr std::string_view green =
        "@fragment fn fragment()->@location(0) vec4f {return vec4f(0,1,0,1);}";
    draw(red);
    EXPECT_EQ(image.readPixel({0, 0}, LayerType::Color), dvec4(255, 0, 0, 255));
    EXPECT_THROW(draw("invalid"), Exception);
    EXPECT_EQ(image.readPixel({0, 0}, LayerType::Color), dvec4(255, 0, 0, 255));
    draw(green);
    EXPECT_EQ(image.readPixel({0, 0}, LayerType::Color), dvec4(0, 255, 0, 255));
    draw(red);
    EXPECT_EQ(runtime->transferStats().renderPipelines, 2);
}
#endif

TEST_F(WebGPUImage, PaddedRgbBackground) {
    auto image = std::make_shared<Image>(size2_t{2, 2}, DataVec3UInt8::get());
    image->getColorLayer()->setSwizzleMask(
        {ImageChannel::Blue, ImageChannel::Zero, ImageChannel::Red, ImageChannel::Alpha});
    const std::array<uint8_t, 12> values{12, 34, 56};
    image->getColorLayer()->getEditableRepresentation<LayerWebGPU>()->upload(
        std::as_bytes(std::span{values}));
    ImageOutport source{"source"};
    source.setData(image);
    source.setValid();
    Background bg{app.get()};
    bg.getInport("inport")->connectTo(&source);
    bg.process();
    const auto result = output(bg).getData();
    EXPECT_EQ(result->readPixel({0, 0}, LayerType::Color), dvec4(56, 0, 12, 255));
    EXPECT_EQ(result->getColorLayer()->getSwizzleMask(), swizzlemasks::rgba);
}

}  // namespace
}  // namespace inviwo::webgpu
