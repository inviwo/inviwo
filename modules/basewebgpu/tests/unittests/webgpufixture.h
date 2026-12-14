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

#pragma once

#include <inviwo/basewebgpu/basewebgpumodulesharedlibrary.h>
#include <inviwo/webgpu/webgpumodule.h>
#include <inviwo/webgpu/webgpuruntime.h>
#include <inviwo/webgpu/webgpumodulesharedlibrary.h>
#include <modules/base/basemodulesharedlibrary.h>
#include <inviwo/core/common/coremodulesharedlibrary.h>
#include <inviwo/core/common/inviwoapplication.h>
#include <inviwo/core/common/inviwomodulefactoryobject.h>
#include <inviwo/core/processors/processorfactory.h>
#include <inviwo/core/util/exception.h>
#include <inviwo/core/util/logcentral.h>

#include <warn/push>
#include <warn/ignore/all>
#include <gtest/gtest.h>
#include <warn/pop>

#include <cstdlib>
#include <memory>
#include <string_view>
#include <vector>

namespace inviwo::webgpu {

namespace {

class WebGPUFixture : public ::testing::Test {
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

    LogCentral logger;
    std::unique_ptr<InviwoApplication> app;
    Runtime* runtime = nullptr;
};

}  // namespace
}  // namespace inviwo::webgpu
