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
#include <inviwo/webgpu/webgpumodule.h>
#include <inviwo/webgpu/webgpumodulesharedlibrary.h>
#include <modules/glfw/glfwmodulesharedlibrary.h>
#include <modules/opengl/openglmodulesharedlibrary.h>
#include <modules/opengl/buffer/buffergl.h>

#include <inviwo/core/common/coremodulesharedlibrary.h>
#include <inviwo/core/common/inviwoapplication.h>
#include <inviwo/core/common/inviwomodulefactoryobject.h>
#include <inviwo/core/datastructures/buffer/buffer.h>
#include <inviwo/core/datastructures/buffer/bufferram.h>
#include <inviwo/core/util/logcentral.h>

#include <warn/push>
#include <warn/ignore/all>
#include <gtest/gtest.h>
#include <warn/pop>

#include <array>
#include <cstdlib>
#include <memory>
#include <span>
#include <string_view>
#include <vector>

namespace inviwo {

TEST(WebGPUMixed, GLThroughRAMAndBack) {
    LogCentral logger;
    LogCentral::init(&logger);
    InviwoApplication app{"Inviwo-WebGPU-GL"};
    app.resizePool(0);
    std::vector<std::unique_ptr<InviwoModuleFactoryObject>> modules;
    modules.emplace_back(createInviwoCore());
    modules.emplace_back(createOpenGLModule());
    modules.emplace_back(createGLFWModule());
    modules.emplace_back(createWebGPUModule());
    app.registerModules(std::move(modules));
    auto* module = dynamic_cast<WebGPUModule*>(app.getModuleByIdentifier("WebGPU"));
    ASSERT_NE(module, nullptr);
    auto& runtime = module->getRuntime();
    const auto info = runtime.info();
    const auto* required = std::getenv("IVW_WEBGPU_REQUIRE_ADAPTER");
    if ((!required || std::string_view{required} != "1") &&
        (info.status == webgpu::Status::Unavailable || !app.getModuleByIdentifier("GLFW"))) {
        GTEST_SKIP() << "OpenGL and WebGPU adapters required";
    }
    ASSERT_NE(app.getModuleByIdentifier("GLFW"), nullptr);
    ASSERT_EQ(info.status, webgpu::Status::Ready) << info.message;

    std::array<uint32_t, 5> values{0, 1, 0x7fffffffu, 0x80000000u, 0xffffffffu};
    Buffer<uint32_t> buffer(values.size());
    auto* gl = buffer.getEditableRepresentation<BufferGL>();
    gl->upload(values.data(), sizeof(values));
    ASSERT_FALSE(buffer.hasRepresentation<BufferRAM>());

    auto* gpu = buffer.getEditableRepresentation<BufferWebGPU>();
    ASSERT_TRUE(buffer.hasRepresentation<BufferRAM>());
    EXPECT_FALSE(gl->isValid());
    EXPECT_EQ(runtime.transferStats().uploads, 1u);
    EXPECT_EQ(runtime.transferStats().uploadedBytes, sizeof(values));
    EXPECT_EQ(runtime.transferStats().downloads, 0u);

    // Force the reverse path from WebGPU while the old GL and RAM copies are stale.
    auto* back = buffer.getEditableRepresentation<BufferGL>();
    EXPECT_EQ(back, gl);
    EXPECT_FALSE(gpu->isValid());
    std::array<uint32_t, 5> result{};
    back->download(result.data());
    EXPECT_EQ(values, result);
    EXPECT_EQ(runtime.transferStats().downloads, 1u);
    EXPECT_EQ(runtime.transferStats().downloadedBytes, sizeof(values));
    // Change the WebGPU copy and verify that the previously cached GL data is replaced.
    values[2] = 37;
    buffer.getEditableRepresentation<BufferWebGPU>()->upload(std::as_bytes(std::span{values}));
    buffer.getRepresentation<BufferGL>()->download(result.data());
    EXPECT_EQ(result, values);
    EXPECT_EQ(runtime.transferStats().downloads, 2u);
}

}  // namespace inviwo
