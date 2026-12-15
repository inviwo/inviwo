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

#include <inviwo/webgpu/buffer/bufferwebgpu.h>
#include <inviwo/webgpu/image/layercompute.h>
#include <inviwo/webgpu/image/layerwebgpu.h>
#include <inviwo/webgpu/image/imagewebgpu.h>
#include <inviwo/webgpu/rendering/renderpass.h>
#include <inviwo/core/datastructures/image/image.h>
#include <inviwo/webgpu/volume/volumewebgpu.h>
#include <inviwo/webgpu/webgpumodule.h>
#include <inviwo/webgpu/webgpumodulesharedlibrary.h>
#include <inviwo/core/common/coremodulesharedlibrary.h>
#include <inviwo/core/common/inviwoapplication.h>
#include <inviwo/core/common/inviwomodulefactoryobject.h>
#include <inviwo/core/datastructures/buffer/buffer.h>
#include <inviwo/core/datastructures/buffer/bufferram.h>
#include <inviwo/core/datastructures/image/layer.h>
#include <inviwo/core/datastructures/image/layerram.h>
#include <inviwo/core/datastructures/volume/volume.h>
#include <inviwo/core/datastructures/volume/volumeram.h>
#include <inviwo/core/util/exception.h>
#include <inviwo/core/util/logcentral.h>

#include <warn/push>
#include <warn/ignore/all>
#include <gtest/gtest.h>
#include <warn/pop>

#include <array>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <memory>
#include <numeric>
#include <span>
#include <string_view>
#include <vector>

namespace inviwo {

namespace {

class WebGPUData : public ::testing::Test {
protected:
    void SetUp() override {
        LogCentral::init(&logger);
        app = std::make_unique<InviwoApplication>("Inviwo-Unittests-WebGPU");
        app->resizePool(0);
        std::vector<std::unique_ptr<InviwoModuleFactoryObject>> modules;
        modules.emplace_back(createInviwoCore());
        modules.emplace_back(createWebGPUModule());
        app->registerModules(std::move(modules));
        auto* module = dynamic_cast<WebGPUModule*>(app->getModuleByIdentifier("WebGPU"));
        ASSERT_NE(module, nullptr);
        runtime = &module->getRuntime();
        auto info = runtime->info();
        const auto* required = std::getenv("IVW_WEBGPU_REQUIRE_ADAPTER");
        if (info.status == webgpu::Status::Unavailable &&
            (!required || std::string_view{required} != "1")) {
            GTEST_SKIP() << info.message;
        }
        ASSERT_EQ(info.status, webgpu::Status::Ready) << info.message;
    }

    LogCentral logger;
    std::unique_ptr<InviwoApplication> app;
    webgpu::Runtime* runtime = nullptr;
};

TEST_F(WebGPUData, BufferPaddingReuseAndClone) {
    Buffer<uint8_t> buffer(7, BufferUsage::Dynamic);
    auto* ram = buffer.getEditableRepresentation<BufferRAM>();
    std::array<uint8_t, 7> values{1, 2, 3, 4, 5, 6, 255};
    std::memcpy(ram->getData(), values.data(), values.size());
    const auto* gpu = buffer.getRepresentation<BufferWebGPU>();
    EXPECT_EQ(gpu->allocationSize(), 8u);
    EXPECT_EQ(gpu->sizeInBytes(), 7u);
    EXPECT_EQ(gpu->getBufferUsage(), BufferUsage::Dynamic);
    EXPECT_EQ(buffer.getRepresentation<BufferWebGPU>(), gpu);
    EXPECT_EQ(runtime->transferStats().uploads, 1u);
    auto clone = std::unique_ptr<BufferWebGPU>{gpu->clone()};
    EXPECT_EQ(runtime->transferStats().deviceCopies, 1u);
    EXPECT_EQ(runtime->transferStats().downloads, 0u);
    const auto count = runtime->transferStats().allocations;
    auto* editable = buffer.getEditableRepresentation<BufferWebGPU>();
    EXPECT_FALSE(ram->isValid());
    auto changed = values;
    changed[6] = 37;
    editable->upload(std::as_bytes(std::span{changed}));
    EXPECT_EQ(buffer.getRepresentation<BufferRAM>(), ram);
    EXPECT_EQ(std::memcmp(ram->getData(), changed.data(), 7), 0);
    ram = buffer.getEditableRepresentation<BufferRAM>();
    static_cast<uint8_t*>(ram->getData())[0] = 23;
    EXPECT_EQ(buffer.getRepresentation<BufferWebGPU>(), gpu);
    EXPECT_EQ(runtime->transferStats().allocations, count);
    std::array<uint8_t, 7> result{};
    clone->download(std::as_writable_bytes(std::span{result}));
    EXPECT_EQ(result, values);
    buffer.getEditableRepresentation<BufferWebGPU>()->setSize(11);
    EXPECT_EQ(buffer.getSize(), 11u);
    EXPECT_EQ(static_cast<const uint8_t*>(buffer.getRepresentation<BufferRAM>()->getData())[0], 23);
    buffer.setSize(0);
    EXPECT_EQ(buffer.getRepresentation<BufferWebGPU>()->getSize(), 0u);
    Buffer<uint32_t, BufferTarget::Index> indices(3);
    auto* index = indices.getEditableRepresentation<BufferWebGPU>();
    EXPECT_EQ(index->getBufferTarget(), BufferTarget::Index);
    EXPECT_EQ(indices.getRepresentation<BufferRAM>()->getBufferTarget(), BufferTarget::Index);
}

TEST_F(WebGPUData, VolumeTextureFormats) {
    for (int i = static_cast<int>(DataFormatId::Float32);
         i <= static_cast<int>(DataFormatId::Vec4UInt64); ++i) {
        const auto* format = DataFormatBase::get(static_cast<DataFormatId>(i));
        SCOPED_TRACE(format->getString());
        Volume volume{{17, 9, 5},
                      format,
                      swizzlemasks::rgb,
                      InterpolationType::Nearest,
                      wrapping3d::mirrorAll};
        auto* ram = volume.getEditableRepresentation<VolumeRAM>();
        const size_t size = 17 * 9 * 5 * format->getSizeInBytes();
        std::vector<uint8_t> bytes(size);
        std::iota(bytes.begin(), bytes.end(), uint8_t{0});
        std::memcpy(ram->getData(), bytes.data(), size);
        if (format->getPrecision() == 64) {
            EXPECT_THROW(volume.getRepresentation<VolumeWebGPU>(), Exception);
            EXPECT_TRUE(ram->isValid());
            EXPECT_EQ(volume.getRepresentation<VolumeRAM>(), ram);
            continue;
        }
        auto* gpu = volume.getEditableRepresentation<VolumeWebGPU>();
        EXPECT_EQ(volume.getRep<kind::WebGPU>(), gpu);
        EXPECT_EQ(gpu->getWrapping(), wrapping3d::mirrorAll);
        EXPECT_EQ(gpu->getInterpolation(), InterpolationType::Nearest);
        EXPECT_EQ(gpu->getSwizzleMask(), swizzlemasks::rgb);
        EXPECT_EQ(gpu->getDataFormat(), format);
        EXPECT_EQ(gpu->allocationSize(), format->getComponents() == 3 ? size / 3 * 4 : size);
        EXPECT_FALSE(gpu->isLossy());
        auto copy = std::unique_ptr<VolumeWebGPU>{gpu->clone()};
        std::vector<std::byte> zero(size);
        gpu->upload(zero);
        EXPECT_EQ(std::memcmp(volume.getRepresentation<VolumeRAM>()->getData(), zero.data(), size),
                  0);
        copy->download(zero);
        EXPECT_EQ(std::memcmp(zero.data(), bytes.data(), size), 0);
    }
    EXPECT_EQ(runtime->transferStats().residentBytes, 0u);
}

TEST_F(WebGPUData, SingleVoxelReadback) {
    constexpr size3_t dims{7, 5, 3};
    constexpr size3_t pos{4, 2, 1};
    for (int i = static_cast<int>(DataFormatId::Float32);
         i <= static_cast<int>(DataFormatId::Vec4UInt64); ++i) {
        const auto* format = DataFormatBase::get(static_cast<DataFormatId>(i));
        if (format->getPrecision() == 64) continue;
        SCOPED_TRACE(format->getString());
        Volume cpu{dims, format};
        auto* reference = cpu.getEditableRepresentation<VolumeRAM>();
        Volume volume{dims, format};
        auto* gpu = volume.getEditableRepresentation<VolumeWebGPU>();
        std::memset(reference->getData(), 0, gpu->sizeInBytes());
        reference->setFromNormalizedDVec4(pos, {0.25, 0.875, 0.5, 0.75});
        if (format->getNumericType() == NumericType::Float) {
            reference->setFromDVec4(pos, {-2.25, 7.5, -0.5, 0.75});
        }
        gpu->upload({static_cast<const std::byte*>(reference->getData()), gpu->sizeInBytes()});
        const auto before = runtime->transferStats();
        for (const auto p : {pos, size3_t{0}, dims - size3_t{1}}) {
            const auto sample = gpu->readVoxel(p);
            EXPECT_EQ(sample.value, reference->getAsDVec4(p));
            EXPECT_EQ(sample.normalized, reference->getAsNormalizedDVec4(p));
        }
        EXPECT_THROW(gpu->readVoxel({dims.x, 0, 0}), Exception);
        EXPECT_THROW(gpu->readVoxel({0, dims.y, 0}), Exception);
        EXPECT_THROW(gpu->readVoxel({0, 0, dims.z}), Exception);
        const auto after = runtime->transferStats();
        EXPECT_EQ(after.voxelReadbacks - before.voxelReadbacks, 3);
        EXPECT_EQ(after.voxelBytes - before.voxelBytes, 3 * format->getSizeInBytes());
        EXPECT_EQ(after.mappings - before.mappings, 3);
        EXPECT_EQ(after.pixelReadbacks, 0);
        EXPECT_EQ(after.downloads, 0);
        EXPECT_LE(after.stagingBytes, 16);
        EXPECT_FALSE(volume.hasRepresentation<VolumeRAM>());
    }
}

TEST_F(WebGPUData, SlabsResizeAndInvalidation) {
    Volume volume{{513, 257, 5}, DataVec3Float32::get()};
    auto* gpu = volume.getEditableRepresentation<VolumeWebGPU>();
    EXPECT_FALSE(volume.hasRepresentation<VolumeRAM>());
    std::vector<float> values(513 * 257 * 5 * 3);
    std::iota(values.begin(), values.end(), 0.0f);
    gpu->upload(std::as_bytes(std::span{values}));
    auto* ram = volume.getEditableRepresentation<VolumeRAM>();
    EXPECT_EQ(std::memcmp(ram->getData(), values.data(), gpu->sizeInBytes()), 0);
    EXPECT_GT(runtime->transferStats().mappings, 1u);
    EXPECT_LE(runtime->transferStats().stagingBytes, 8u * 1024 * 1024);
    EXPECT_FALSE(gpu->isValid());
    const auto allocations = runtime->transferStats().allocations;
    ram->setDimensions({7, 3, 2});
    ram->setWrapping(wrapping3d::repeatAll);
    std::memset(ram->getData(), 0, 7 * 3 * 2 * 3 * sizeof(float));
    EXPECT_EQ(volume.getRepresentation<VolumeWebGPU>(), gpu);
    EXPECT_EQ(gpu->getDimensions(), size3_t(7, 3, 2));
    EXPECT_EQ(gpu->getWrapping(), wrapping3d::repeatAll);
    EXPECT_EQ(runtime->transferStats().allocations, allocations + 1);
    EXPECT_THROW(gpu->setDimensions({runtime->info().maxTextureDimension3D + 1, 1, 1}), Exception);
    EXPECT_EQ(gpu->getDimensions(), size3_t(7, 3, 2));
    EXPECT_THROW(gpu->upload({}), Exception);
    EXPECT_THROW(gpu->download({}), Exception);
}

TEST_F(WebGPUData, LogicalChannelRanges) {
    constexpr size2_t dims{17, 9};
    constexpr auto inf = std::numeric_limits<float>::infinity();
    constexpr auto nan = std::numeric_limits<float>::quiet_NaN();
    Layer layer{dims, DataVec3Float32::get()};
    std::array<vec3, dims.x * dims.y> values;
    values.fill(vec3{-5.5f, nan, 7.25f});
    values.front() = vec3{-inf, inf, 10.5f};
    values.back() = vec3{-2.0f, -inf, nan};
    auto& texture = *layer.getEditableRepresentation<LayerWebGPU>();
    texture.upload(std::as_bytes(std::span{values}));
    auto ranges = webgpu::layerRanges(texture);
    EXPECT_EQ(ranges[0], dvec2(-5.5, -2.0));
    EXPECT_FALSE(ranges[1]);
    EXPECT_EQ(ranges[2], dvec2(7.25, 10.5));
    EXPECT_FALSE(ranges[3]);
    EXPECT_EQ(runtime->transferStats().rangeBytes, 24);

    Layer bytes{size2_t{2, 1}, DataVec2UInt8::get()};
    const std::array<uint8_t, 4> pixels{2, 255, 201, 111};
    auto& packed = *bytes.getEditableRepresentation<LayerWebGPU>();
    packed.upload(std::as_bytes(std::span{pixels}));
    ranges = webgpu::layerRanges(packed);
    EXPECT_EQ(ranges[0], dvec2(2, 201));
    EXPECT_EQ(ranges[1], dvec2(111, 255));
    EXPECT_FALSE(ranges[2]);
    EXPECT_FALSE(ranges[3]);
    const auto stats = runtime->transferStats();
    EXPECT_EQ(stats.rangeReadbacks, 2);
    EXPECT_EQ(stats.rangeBytes, 40);
    EXPECT_EQ(stats.downloads, 0);
}

TEST_F(WebGPUData, DepthPickingAndLayerResize) {
    Layer depth{{5, 3}, DataFloat32::get(), LayerType::Depth};
    auto* ram = depth.getEditableRepresentation<LayerRAM>();
    std::array<float, 15> values{};
    for (size_t i = 0; i < values.size(); ++i) values[i] = static_cast<float>(i) / 14;
    std::memcpy(ram->getData(), values.data(), sizeof(values));
    auto* gpu = depth.getEditableRepresentation<LayerWebGPU>();
    EXPECT_EQ(gpu->getLayerType(), LayerType::Depth);
    auto invalidDepth = values;
    invalidDepth.back() = 1.5f;
    EXPECT_THROW(gpu->upload(std::as_bytes(std::span{invalidDepth})), Exception);
    EXPECT_EQ(
        std::memcmp(depth.getRepresentation<LayerRAM>()->getData(), values.data(), sizeof(values)),
        0);

    Layer picking{{3, 1}, DataVec4UInt8::get(), LayerType::Picking};
    auto* ids = picking.getEditableRepresentation<LayerWebGPU>();
    const std::array<uint32_t, 3> input{0x00000000u, 0x7ffe01ffu, 0xff000080u};
    ids->upload(std::as_bytes(std::span{input}));
    Layer scaled{{6, 2}, DataVec4UInt8::get(), LayerType::Picking};
    const auto start = runtime->transferStats();
    ASSERT_TRUE(ids->copyRepresentationsTo(scaled.getEditableRepresentation<LayerWebGPU>()));
    EXPECT_EQ(runtime->transferStats().downloads, start.downloads);
    const auto* output =
        static_cast<const std::byte*>(scaled.getRepresentation<LayerRAM>()->getData());
    for (size_t i = 0; i < 12; ++i) {
        EXPECT_EQ(std::memcmp(output + i * 4, &input[(i % 6) / 2], 4), 0);
    }
    EXPECT_FALSE(ids->copyRepresentationsTo(gpu));
}

TEST_F(WebGPUData, FragmentEntryPoints) {
    Image image{{3, 2}};
    auto& color = image.getEditableRepresentation<ImageWebGPU>()->editableLayer(LayerType::Color);
    webgpu::Draw draw{.label = "Fragment entry points", .shader = R"(
        @fragment fn fragment() -> @location(0) vec4f { return vec4f(0, 0, 1, 1); }
        @fragment fn green() -> @location(0) vec4f { return vec4f(0, 1, 0, 1); }
    )"};
    webgpu::render({color}, draw);
    EXPECT_EQ(image.readPixel({0, 0}, LayerType::Color), dvec4(0, 0, 255, 255));
    draw.fragmentEntry = "green";
    webgpu::render({color}, draw);
    EXPECT_EQ(image.readPixel({0, 0}, LayerType::Color), dvec4(0, 255, 0, 255));
    draw.fragmentEntry = "fragment";
    webgpu::render({color}, draw);
    EXPECT_EQ(image.readPixel({0, 0}, LayerType::Color), dvec4(0, 0, 255, 255));
    EXPECT_EQ(runtime->transferStats().renderPipelines, 2);
}

TEST_F(WebGPUData, ImageAttachmentsAndPixelReads) {
    Image src{{5, 3}};
    auto* rep = src.getEditableRepresentation<ImageWebGPU>();
    auto& color = rep->editableLayer(LayerType::Color);
    auto& depth = rep->editableLayer(LayerType::Depth);
    auto& picking = rep->editableLayer(LayerType::Picking);
    EXPECT_EQ(depth.getLayerType(), LayerType::Depth);
    EXPECT_EQ(picking.getLayerType(), LayerType::Picking);
    EXPECT_EQ(src.getDepthLayer()->config().orDefault().reprConfig().type, LayerType::Depth);
    webgpu::render({color, &depth, &picking},
                   {.label = "Clear test", .shader = {}, .clearColor = vec4{1, 0, 0, 1}});
    EXPECT_TRUE(rep->isValid());
    EXPECT_EQ(src.readPixel({0, 0}, LayerType::Color), dvec4(255, 0, 0, 255));
    EXPECT_EQ(src.readPixel({2, 1}, LayerType::Depth).x, 1.0);
    EXPECT_EQ(src.readPixel({1, 1}, LayerType::Picking), dvec4(0));
    EXPECT_EQ(runtime->transferStats().downloads, 0u);
    EXPECT_EQ(runtime->transferStats().pixelReadbacks, 3u);
    auto extra = std::make_shared<Layer>(size2_t{5, 3}, DataUInt16::get());
    src.addColorLayer(extra);
    EXPECT_FALSE(rep->isValid());
    rep = src.getEditableRepresentation<ImageWebGPU>();
    std::array<uint16_t, 15> labels{};
    labels[14] = 65534;
    rep->editableLayer(LayerType::Color, 1).upload(std::as_bytes(std::span{labels}));
    EXPECT_EQ(src.readPixel({4, 2}, LayerType::Color, 1).x, 65534);
    auto copy = std::unique_ptr<Image>{src.clone()};
    EXPECT_EQ(copy->getRepresentation<ImageWebGPU>()->colorCount(), 2u);
    EXPECT_EQ(copy->readPixel({4, 2}, LayerType::Color, 1).x, 65534);
    copy->setDimensions({10, 6});
    src.copyRepresentationsTo(copy.get());
    EXPECT_EQ(copy->readPixel({9, 5}, LayerType::Color, 1).x, 65534);
    EXPECT_EQ(copy->readPixel({9, 5}, LayerType::Depth).x, 1);
    EXPECT_EQ(runtime->transferStats().downloads, 0u);
    EXPECT_THROW(rep->readPixel({5, 0}, LayerType::Color), Exception);
    src.getColorLayer()->getEditableRepresentation<LayerRAM>();
    EXPECT_FALSE(rep->isValid());
    EXPECT_TRUE(src.getRepresentation<ImageWebGPU>()->isValid());
}

}  // namespace

}  // namespace inviwo
