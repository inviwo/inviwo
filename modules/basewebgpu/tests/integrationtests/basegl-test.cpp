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
#include <inviwo/webgpu/webgpumodule.h>
#include <inviwo/webgpu/webgpumodulesharedlibrary.h>
#include <inviwo/webgpu/webgpuruntime.h>
#include <modules/base/basemodulesharedlibrary.h>
#include <modules/basegl/baseglmodulesharedlibrary.h>
#include <modules/brushingandlinking/brushingandlinkingmodulesharedlibrary.h>
#include <modules/fontrendering/fontrenderingmodulesharedlibrary.h>
#include <modules/glfw/glfwmodulesharedlibrary.h>
#include <modules/opengl/openglmodulesharedlibrary.h>
#include <inviwo/core/common/coremodulesharedlibrary.h>
#include <inviwo/core/common/inviwoapplication.h>
#include <inviwo/core/common/inviwomodulefactoryobject.h>
#include <inviwo/core/datastructures/volume/volume.h>
#include <inviwo/core/datastructures/volume/volumeram.h>
#include <inviwo/core/ports/volumeport.h>
#include <inviwo/core/processors/processor.h>
#include <inviwo/core/processors/processorfactory.h>
#include <inviwo/core/util/logcentral.h>

#include <warn/push>
#include <warn/ignore/all>
#include <gtest/gtest.h>
#include <warn/pop>

#include <cstdlib>
#include <cstring>
#include <memory>
#include <string_view>
#include <vector>

namespace inviwo {

TEST(BaseWebGPU, CompareVolumeProcessorsWithBaseGL) {
    LogCentral logger;
    LogCentral::init(&logger);
    InviwoApplication app{"Inviwo-BaseWebGPU-GL"};
    app.resizePool(0);
    std::vector<std::unique_ptr<InviwoModuleFactoryObject>> modules;
    modules.emplace_back(createInviwoCore());
    modules.emplace_back(createBaseModule());
    modules.emplace_back(createOpenGLModule());
    modules.emplace_back(createGLFWModule());
    modules.emplace_back(createBrushingAndLinkingModule());
    modules.emplace_back(createFontRenderingModule());
    modules.emplace_back(createBaseGLModule());
    modules.emplace_back(createWebGPUModule());
    modules.emplace_back(createBaseWebGPUModule());
    app.registerModules(std::move(modules));
    auto* module = dynamic_cast<WebGPUModule*>(app.getModuleByIdentifier("WebGPU"));
    ASSERT_NE(module, nullptr);
    const auto info = module->getRuntime().info();
    const auto* required = std::getenv("IVW_WEBGPU_REQUIRE_ADAPTER");
    if ((!required || std::string_view{required} != "1") &&
        (info.status == webgpu::Status::Unavailable || !app.getModuleByIdentifier("GLFW"))) {
        GTEST_SKIP() << "OpenGL and WebGPU adapters required";
    }
    ASSERT_NE(app.getModuleByIdentifier("GLFW"), nullptr);
    ASSERT_EQ(info.status, webgpu::Status::Ready) << info.message;

    constexpr size_t n = 17 * 9 * 5;
    auto vector = std::make_shared<Volume>(size3_t{17, 9, 5}, DataVec3Float32::get());
    auto scalar = std::make_shared<Volume>(size3_t{17, 9, 5}, DataFloat32::get());
    auto second = std::make_shared<Volume>(size3_t{17, 9, 5}, DataFloat32::get());
    auto* v = static_cast<vec3*>(vector->getEditableRepresentation<VolumeRAM>()->getData());
    auto* a = static_cast<float*>(scalar->getEditableRepresentation<VolumeRAM>()->getData());
    auto* b = static_cast<float*>(second->getEditableRepresentation<VolumeRAM>()->getData());
    for (size_t i = 0; i < n; ++i) {
        v[i] = i % 2 ? vec3{3, 4, 0} : vec3{0};
        a[i] = i % 2 ? 0.75f : 0.125f;
        b[i] = i % 3 ? 0.5f : 0.25f;
    }
    for (const auto* name : {"VectorMagnitude", "VolumeBinary", "VolumeDiff"}) {
        SCOPED_TRACE(name);
        VolumeOutport source{"field"}, other{"second"};
        source.setData(std::string_view{name} == "VectorMagnitude" ? vector : scalar);
        other.setData(second);
        auto evaluate = [&](std::string prefix) {
            auto processor = app.getProcessorFactory()->createShared(prefix + name);
            if (!processor)
                throw Exception(SourceContext{}, "Missing processor {}{}", prefix, name);
            processor->getInport("inputVolume")->connectTo(&source);
            if (auto* port = processor->getInport("volume2")) port->connectTo(&other);
            processor->initializeResources();
            processor->process();
            auto result =
                dynamic_cast<VolumeOutport&>(*processor->getOutport("outputVolume")).getData();
            processor->getInport("inputVolume")->disconnectFrom(&source);
            if (auto* port = processor->getInport("volume2")) port->disconnectFrom(&other);
            return result;
        };
        auto gl = evaluate("org.inviwo.");
        auto gpu = evaluate("org.inviwo.webgpu.");
        ASSERT_EQ(gpu->getDataFormat(), gl->getDataFormat());
        EXPECT_EQ(gpu->getDimensions(), gl->getDimensions());
        EXPECT_EQ(gpu->dataMap.dataRange, gl->dataMap.dataRange);
        const auto* expected = gl->getRepresentation<VolumeRAM>()->getData();
        const auto* actual = gpu->getRepresentation<VolumeRAM>()->getData();
        if (gl->getDataFormat() == DataUInt8::get()) {
            EXPECT_EQ(std::memcmp(expected, actual, n), 0);
        } else {
            for (size_t i = 0; i < n; ++i) {
                ASSERT_NEAR(static_cast<const float*>(expected)[i],
                            static_cast<const float*>(actual)[i], 1e-5f)
                    << i;
            }
        }
    }
}

}  // namespace inviwo
