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

#include <inviwo/basewebgpu/basewebgpumodulesharedlibrary.h>
#include <inviwo/basewebgpu/processors/volumeprocessors.h>
#include <inviwo/webgpu/webgpumodule.h>
#include <inviwo/webgpu/webgpumodulesharedlibrary.h>
#include <inviwo/webgpu/volume/volumecompute.h>
#include <inviwo/webgpu/volume/volumewebgpu.h>
#include <modules/base/basemodulesharedlibrary.h>
#include <inviwo/core/common/coremodulesharedlibrary.h>
#include <inviwo/core/common/inviwoapplication.h>
#include <inviwo/core/common/inviwomodulefactoryobject.h>
#include <inviwo/core/datastructures/volume/volume.h>
#include <inviwo/core/datastructures/volume/volumeram.h>
#include <inviwo/core/processors/processorfactory.h>
#include <inviwo/core/util/exception.h>
#include <inviwo/core/util/logcentral.h>

#include <warn/push>
#include <warn/ignore/all>
#include <gtest/gtest.h>
#include <warn/pop>

#include <algorithm>
#include <array>
#include <cstdlib>
#include <limits>
#include <memory>
#include <string_view>
#include <vector>

namespace inviwo::webgpu {

namespace {

class WebGPUVolume : public ::testing::Test {
protected:
    void SetUp() override {
        LogCentral::init(&logger);
        app = std::make_unique<InviwoApplication>("Inviwo-Unittests-BaseWebGPU");
        app->resizePool(0);
        std::vector<std::unique_ptr<InviwoModuleFactoryObject>> modules;
        modules.emplace_back(createInviwoCore());
        modules.emplace_back(createBaseModule());
        modules.emplace_back(createWebGPUModule());
        modules.emplace_back(createBaseWebGPUModule());
        app->registerModules(std::move(modules));
        auto* module = dynamic_cast<WebGPUModule*>(app->getModuleByIdentifier("WebGPU"));
        ASSERT_NE(module, nullptr);
        runtime = &module->getRuntime();
        const auto info = runtime->info();
        const auto* required = std::getenv("IVW_WEBGPU_REQUIRE_ADAPTER");
        if (info.status == Status::Unavailable &&
            (!required || std::string_view{required} != "1")) {
            GTEST_SKIP() << info.message;
        }
        ASSERT_EQ(info.status, Status::Ready) << info.message;
    }

    std::shared_ptr<Processor> create(std::string_view identifier, VolumeOutport& input) {
        auto proc = app->getProcessorFactory()->createShared(identifier);
        if (!proc) throw Exception(SourceContext{}, "Missing processor {}", identifier);
        proc->getInport("inputVolume")->connectTo(&input);
        proc->initializeResources();
        return proc;
    }

    VolumeOutport& output(Processor& proc) {
        return dynamic_cast<VolumeOutport&>(*proc.getOutport("outputVolume"));
    }

    LogCentral logger;
    std::unique_ptr<InviwoApplication> app;
    Runtime* runtime = nullptr;
};

TEST_F(WebGPUVolume, MagnitudeToMask) {
    auto field = std::make_shared<Volume>(size3_t{17, 9, 5}, DataVec3Float32::get());
    auto basis = mat3{1.0f};
    basis[0].y = 0.25f;
    field->setBasis(basis);
    field->setOffset(vec3{5, 6, 7});
    field->dataMap.valueRange = {-37, 92};
    auto* data = static_cast<vec3*>(field->getEditableRepresentation<VolumeRAM>()->getData());
    constexpr size_t count = 17 * 9 * 5;
    for (size_t i = 0; i < count; ++i) data[i] = i % 2 ? vec3{3, 4, 0} : vec3{0};

    VolumeOutport source{"field"};
    source.setData(field);
    source.setValid();
    auto magnitude = create("org.inviwo.webgpu.VectorMagnitude", source);
    ASSERT_TRUE(magnitude->isReady());
    magnitude->process();
    auto& port = output(*magnitude);
    port.setValid();
    auto result = port.getData();
    ASSERT_NE(result, nullptr);
    EXPECT_EQ(result->getDataFormat(), DataFloat32::get());
    EXPECT_EQ(result->getDimensions(), field->getDimensions());
    EXPECT_EQ(result->getBasis(), field->getBasis());
    EXPECT_EQ(result->getOffset(), field->getOffset());
    EXPECT_EQ(result->dataMap.dataRange, dvec2(0, 5));
    EXPECT_EQ(result->dataMap.valueRange, dvec2(0, 5));
    EXPECT_FALSE(result->hasRepresentation<VolumeRAM>());
    auto binary = create("org.inviwo.webgpu.VolumeBinary", port);
    binary->process();
    const auto mask = output(*binary).getData();
    EXPECT_EQ(mask->getDataFormat(), DataUInt8::get());
    EXPECT_EQ(mask->dataMap.dataRange, dvec2(0, 255));
    const auto stats = runtime->transferStats();
    EXPECT_EQ(stats.uploads, 1u);
    EXPECT_EQ(stats.downloads, 0u);
    EXPECT_EQ(stats.rangeReadbacks, 1u);
    EXPECT_EQ(stats.rangeBytes, 8u);
    EXPECT_EQ(stats.dispatches, 3u);
    EXPECT_EQ(stats.computePipelines, 3u);
    const auto* computed =
        static_cast<const float*>(result->getRepresentation<VolumeRAM>()->getData());
    const auto* masked =
        static_cast<const uint8_t*>(mask->getRepresentation<VolumeRAM>()->getData());
    for (size_t i = 0; i < count; ++i) {
        EXPECT_FLOAT_EQ(computed[i], i % 2 ? 5.0f : 0.0f);
        EXPECT_EQ(masked[i], i % 2 ? 255 : 0);
    }

    auto* src = field->getRepresentation<VolumeWebGPU>();
    auto* edit = static_cast<vec3*>(field->getEditableRepresentation<VolumeRAM>()->getData());
    edit[0] = vec3{6, 8, 0};
    magnitude->process();
    EXPECT_EQ(field->getRepresentation<VolumeWebGPU>(), src);
    EXPECT_EQ(port.getData()->dataMap.dataRange, dvec2(0, 10));
    EXPECT_EQ(runtime->transferStats().uploads, 2u);
    EXPECT_EQ(runtime->transferStats().computePipelines, stats.computePipelines);
    EXPECT_FLOAT_EQ(computed[0], 0.0f);
    const auto* first = result.get();
    result.reset();
    magnitude->getProperty<BoolProperty>("calculateDataRange_")->set(false);
    magnitude->process();
    EXPECT_EQ(port.getData().get(), first);
    EXPECT_FALSE(port.getData()->getRepresentation<VolumeWebGPU>()->isLossy());
    EXPECT_EQ(runtime->transferStats().rangeReadbacks, 2u);
    const auto* refreshed =
        static_cast<const float*>(port.getData()->getRepresentation<VolumeRAM>()->getData());
    EXPECT_FLOAT_EQ(refreshed[0], 10.0f);
}

TEST_F(WebGPUVolume, ThresholdOperatorsAndSpaces) {
    auto field = std::make_shared<Volume>(size3_t{7, 2, 2}, DataFloat32::get());
    field->dataMap.dataRange = {0, 0.5};
    field->dataMap.valueRange = {-1, 1};
    auto* data = static_cast<float*>(field->getEditableRepresentation<VolumeRAM>()->getData());
    for (int i = 0; i < 28; ++i) data[i] = 0.25f * (i % 3 + 1);
    VolumeOutport source{"source"};
    source.setData(field);
    source.setValid();
    auto binary = create("org.inviwo.webgpu.VolumeBinary", source);
    auto* op = binary->getProperty<BaseOptionProperty>("operator");
    auto* space = binary->getProperty<BaseOptionProperty>("dataSpace");
    auto* threshold = binary->getProperty<FloatProperty>("threshold");
    const std::array values{0.25f, 0.5f, 0.0f};
    for (size_t s = 0; s < values.size(); ++s) {
        space->setSelectedIndex(s);
        threshold->set(values[s]);
        for (size_t index = 0; index < 6; ++index) {
            op->setSelectedIndex(index);
            binary->process();
            const auto mask = output(*binary).getData();
            const auto* bytes =
                static_cast<const uint8_t*>(mask->getRepresentation<VolumeRAM>()->getData());
            for (int i = 0; i < 28; ++i) {
                const float v = data[i];
                const std::array expected{v > 0.5f,  v >= 0.5f, v < 0.5f,
                                          v <= 0.5f, v == 0.5f, v != 0.5f};
                EXPECT_EQ(bytes[i], expected[index] ? 255 : 0);
            }
        }
    }
    EXPECT_EQ(runtime->transferStats().computePipelines, 1u);
    EXPECT_EQ(runtime->transferStats().rangeReadbacks, 0u);
}

TEST_F(WebGPUVolume, DifferenceResamplesSecondVolume) {
    auto a = std::make_shared<Volume>(size3_t{5, 3, 2}, DataFloat32::get());
    auto b = std::make_shared<Volume>(size3_t{2, 2, 2}, DataUInt8::get());
    a->dataMap.dataRange = {-2, 2};
    auto* x = static_cast<float*>(a->getEditableRepresentation<VolumeRAM>()->getData());
    auto* y = static_cast<uint8_t*>(b->getEditableRepresentation<VolumeRAM>()->getData());
    std::fill_n(x, 30, 0.0f);
    for (int i = 0; i < 8; ++i) y[i] = i % 2 ? 255 : 0;
    VolumeOutport first{"first"}, second{"second"};
    first.setData(a);
    second.setData(b);
    auto diff = create("org.inviwo.webgpu.VolumeDiff", first);
    diff->getInport("volume2")->connectTo(&second);
    diff->process();
    const auto result = output(*diff).getData();
    EXPECT_EQ(runtime->transferStats().uploads, 2u);
    EXPECT_EQ(runtime->transferStats().downloads, 0u);
    const auto* data = static_cast<const float*>(result->getRepresentation<VolumeRAM>()->getData());
    for (int i = 0; i < 30; ++i) {
        const auto sample = std::clamp((i % 5 + 0.5f) * 2.0f / 5.0f - 0.5f, 0.0f, 1.0f);
        EXPECT_NEAR(data[i], (0.5f - sample + 1.0f) / 2.0f, 1e-6f);
    }
}

TEST_F(WebGPUVolume, FiniteRangeAndScalarPassthrough) {
    auto volume = std::make_shared<Volume>(size3_t{2, 2, 2}, DataFloat32::get());
    auto* data = static_cast<float*>(volume->getEditableRepresentation<VolumeRAM>()->getData());
    constexpr auto inf = std::numeric_limits<float>::infinity();
    constexpr auto nan = std::numeric_limits<float>::quiet_NaN();
    std::fill_n(data, 8, nan);
    EXPECT_FALSE(volumeRange(*volume->getRep<kind::WebGPU>()));
    data = static_cast<float*>(volume->getEditableRepresentation<VolumeRAM>()->getData());
    data[0] = -inf;
    data[1] = inf;
    data[2] = -3;
    data[3] = 5;
    EXPECT_EQ(volumeRange(*volume->getRep<kind::WebGPU>()), std::optional{dvec2(-3, 5)});
    data = static_cast<float*>(volume->getEditableRepresentation<VolumeRAM>()->getData());
    std::fill_n(data, 8, -2.0f);
    VolumeOutport source{"source"};
    source.setData(volume);
    auto magnitude = create("org.inviwo.webgpu.VectorMagnitude", source);
    magnitude->process();
    const auto result = output(*magnitude).getData();
    EXPECT_EQ(result->dataMap.dataRange, DataMapper::defaultDataRangeFor(DataFloat32::get()));
    const auto* values =
        static_cast<const float*>(result->getRepresentation<VolumeRAM>()->getData());
    EXPECT_FLOAT_EQ(values[0], -2.0f);
    auto invalid = std::make_shared<Volume>(size3_t{3, 1, 2}, DataFloat32::get());
    source.setData(invalid);
    EXPECT_THROW(magnitude->process(), Exception);
}

}  // namespace

}  // namespace inviwo::webgpu
