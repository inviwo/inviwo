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

#include <inviwo/webgpu/webgpucapabilities.h>
#include <inviwo/webgpu/webgpumodule.h>
#include <inviwo/webgpu/webgpumodulesharedlibrary.h>
#include <inviwo/webgpu/webgpuruntime.h>
#include <inviwo/webgpu/webgpusettings.h>
#include <inviwo/core/common/coremodulesharedlibrary.h>
#include <inviwo/core/common/inviwoapplication.h>
#include <inviwo/core/common/inviwomodulefactoryobject.h>
#include <inviwo/core/util/exception.h>
#include <inviwo/core/util/logcentral.h>

#include <warn/push>
#include <warn/ignore/all>
#include <gtest/gtest.h>
#include <warn/pop>

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <future>
#include <iostream>
#include <memory>
#include <numeric>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace inviwo::webgpu {

namespace {

constexpr std::string_view transform = R"(
    @group(0) @binding(0) var<storage, read_write> data: array<u32>;

    @compute @workgroup_size(8)
    fn main(@builtin(global_invocation_id) id: vec3<u32>) {
        if (id.x < arrayLength(&data)) {
            data[id.x] = 3u * data[id.x] + 1u;
        }
    }
)";

bool requireAdapter() {
    const auto* value = std::getenv("IVW_WEBGPU_REQUIRE_ADAPTER");
    return value && std::string_view{value} == "1";
}

TEST(WebGPURuntime, HeadlessComputeAndRecreate) {
    for (int iteration = 0; iteration < 2; ++iteration) {
        SCOPED_TRACE(iteration);
        LogCentral logger;
        LogCentral::init(&logger);
        InviwoApplication app{"Inviwo-Unittests-WebGPU"};
        app.resizePool(0);
        std::vector<std::unique_ptr<InviwoModuleFactoryObject>> modules;
        modules.emplace_back(createInviwoCore());
        modules.emplace_back(createWebGPUModule());
        app.registerModules(std::move(modules));
        auto* module = dynamic_cast<WebGPUModule*>(app.getModuleByIdentifier("WebGPU"));
        ASSERT_NE(module, nullptr);
        ASSERT_NE(app.getSettingsByType<WebGPUSettings>(), nullptr);
        auto* capabilities = app.getCapabilitiesByType<WebGPUCapabilities>();
        ASSERT_NE(capabilities, nullptr);
        auto& runtime = module->getRuntime();
        const auto info = capabilities->info();
        if (iteration == 0 && info.status == Status::Unavailable && !requireAdapter()) {
            GTEST_SKIP() << info.message;
        }
        ASSERT_EQ(info.status, Status::Ready) << info.message;
#ifdef __APPLE__
        EXPECT_EQ(info.backend, "Metal");
#endif
        EXPECT_FALSE(info.adapter.empty());
        EXPECT_GT(info.maxStorageBufferBindingSize, 0u);
        EXPECT_GE(info.maxBufferSize, info.maxStorageBufferBindingSize);
        EXPECT_GT(info.maxTextureDimension3D, 0u);
        EXPECT_GE(info.maxComputeInvocationsPerWorkgroup, 8u);
        EXPECT_GE(info.maxComputeWorkgroupsPerDimension, 3u);
        EXPECT_FALSE(info.deviceFloat32Filterable);

        std::cout << "WebGPU " << info.backend << " on " << info.adapter << " (" << info.vendor
                  << "), buffer bytes " << info.maxBufferSize << ", storage binding bytes "
                  << info.maxStorageBufferBindingSize << ", max 2D and 3D dimensions "
                  << info.maxTextureDimension2D << " and " << info.maxTextureDimension3D
                  << ", invocations per workgroup " << info.maxComputeInvocationsPerWorkgroup
                  << ", float32 filtering supported " << info.adapterFloat32Filterable
                  << " and enabled " << info.deviceFloat32Filterable << '\n';

        std::array<std::uint32_t, 17> data;
        std::iota(data.begin(), data.end(), 0u);
        auto expected = data;
        for (int pass = 0; pass < 2; ++pass) {
            for (auto& value : expected) value = 3u * value + 1u;
            runtime.dispatch(transform, std::as_writable_bytes(std::span{data}), 3);
            EXPECT_EQ(data, expected);
        }
    }
}

TEST(WebGPURuntime, UnavailableBackend) {
#ifdef _WIN32
    Runtime runtime{Backend::Metal};
#else
    Runtime runtime{Backend::D3D12};
#endif
    const auto info = runtime.info();
    EXPECT_EQ(info.status, Status::Unavailable) << info.message;
    EXPECT_FALSE(info.message.empty());
    std::array<std::uint32_t, 1> data{7};
    EXPECT_THROW(runtime.dispatch(transform, std::as_writable_bytes(std::span{data}), 1),
                 Exception);
    EXPECT_EQ(data[0], 7u);
}

TEST(WebGPURuntime, ValidationAndRecovery) {
    Runtime runtime;
    const auto info = runtime.info();
    if (info.status == Status::Unavailable && !requireAdapter()) {
        GTEST_SKIP() << info.message;
    }
    ASSERT_EQ(info.status, Status::Ready) << info.message;
    std::array<std::uint32_t, 1> data{11};
    const auto bytes = std::as_writable_bytes(std::span{data});
    EXPECT_THROW(runtime.dispatch(transform, {}, 1), Exception);
    EXPECT_THROW(runtime.dispatch(transform, bytes.first(3), 1), Exception);
    EXPECT_THROW(runtime.dispatch(transform, bytes, 0), Exception);
    EXPECT_THROW(runtime.dispatch(transform, bytes, info.maxComputeWorkgroupsPerDimension + 1),
                 Exception);
    try {
        runtime.dispatch("invalid WGSL", bytes, 1);
        FAIL() << "Invalid WGSL was accepted";
    } catch (const Exception& e) {
        EXPECT_NE(e.getMessage().find("Compile compute pipeline"), std::string::npos) << e.what();
    }

    // A valid shader with the wrong storage binding fails during pass setup.
    constexpr std::string_view wrongBinding = R"(
        @group(0) @binding(1) var<storage, read_write> data: array<u32>;
        @compute @workgroup_size(1) fn main() { data[0] = 0u; }
    )";
    EXPECT_THROW(runtime.dispatch(wrongBinding, bytes, 1), Exception);
    EXPECT_EQ(data[0], 11u);
    EXPECT_EQ(runtime.info().status, Status::Ready);
    runtime.dispatch(transform, bytes, 1);
    EXPECT_EQ(data[0], 34u);
}

TEST(WebGPURuntime, IndependentCallers) {
    Runtime runtime;
    const auto info = runtime.info();
    if (info.status == Status::Unavailable && !requireAdapter()) {
        GTEST_SKIP() << info.message;
    }
    ASSERT_EQ(info.status, Status::Ready) << info.message;

    // Both callers share the queue and event pump. Keep the validation error
    // local to the failing call and read the other caller's own buffer back.
    auto compute = [&runtime](std::string_view code, std::uint32_t input) {
        std::array<std::uint32_t, 1> data{input};
        runtime.dispatch(code, std::as_writable_bytes(std::span{data}), 1);
        return data.front();
    };
    auto invalid = std::async(std::launch::async, compute, "invalid WGSL", 1u);
    auto valid = std::async(std::launch::async, compute, transform, 4u);
    EXPECT_THROW(static_cast<void>(invalid.get()), Exception);
    EXPECT_EQ(valid.get(), 13u);
    EXPECT_EQ(runtime.info().status, Status::Ready);
}

}  // namespace

}  // namespace inviwo::webgpu
