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

#include <inviwo/webgpu/canvasprocessorwebgpu.h>
#include <inviwo/core/common/inviwomodule.h>
#include <inviwo/core/datastructures/image/layer.h>
#include <inviwo/core/datastructures/image/layerram.h>
#include <inviwo/core/network/networklock.h>
#include <inviwo/core/network/networkutils.h>
#include <inviwo/core/network/processornetwork.h>
#include <inviwo/core/network/workspacemanager.h>
#include <inviwo/core/processors/processorfactoryobject.h>
#include <inviwo/core/util/stringconversion.h>

#ifdef IVW_TEST_WEBGPU_PNG
#include <inviwo/png/pngreader.h>
#endif

#include <algorithm>
#include <filesystem>
#include <string>

namespace inviwo::webgpu {
namespace {

using WebGPURegression = WebGPUFixture;

void checkCanvas(CanvasProcessorWebGPU& canvas, const std::filesystem::path& directory) {
    SCOPED_TRACE(canvas.getIdentifier());
    const auto file = directory / (std::string{canvas.getIdentifier()} + ".png");
    ASSERT_TRUE(std::filesystem::is_regular_file(file)) << file;
    ASSERT_TRUE(canvas.isValid());
    const auto* layer = canvas.getVisibleLayer();
    ASSERT_NE(layer, nullptr);
    ASSERT_EQ(layer->getDimensions(), canvas.getCustomDimensions());
#ifdef IVW_TEST_WEBGPU_PNG
    const auto reference = PNGLayerReader{}.readData(file);
    const auto size = reference->getDimensions();
    ASSERT_EQ(size, layer->getDimensions());
    ASSERT_EQ(reference->getDataFormat()->getComponents(), layer->getDataFormat()->getComponents());
    const auto* expected = reference->getRepresentation<LayerRAM>();
    const auto* actual = layer->getRepresentation<LayerRAM>();
    // Compare the visible values before PNG quantization. Float layers are
    // exported as 16-bit PNGs. Allow one 8-bit step across GPU adapters.
    for (size_t y = 0; y < size.y; ++y) {
        for (size_t x = 0; x < size.x; ++x) {
            const auto ref = expected->getAsNormalizedDVec4({x, y});
            const auto value = glm::clamp(actual->getAsNormalizedDVec4({x, y}), 0.0, 1.0);
            for (size_t c = 0; c < layer->getDataFormat()->getComponents(); ++c) {
                ASSERT_NEAR(value[c], ref[c], 1.0 / 255.0 + 1e-7)
                    << x << "," << y << " component " << c;
            }
        }
    }
#endif
}

void checkWorkspace(InviwoApplication& app, const InviwoModule& module, const std::string& id) {
    SCOPED_TRACE(id);
    const auto name = toLower(id.substr(id.rfind('.') + 1));
    const auto directory = module.getPath() / "tests/regression" / name;
    const auto file = directory / (name + ".inv");
    ASSERT_TRUE(std::filesystem::is_regular_file(file)) << file;
    auto* network = app.getProcessorNetwork();
    // Let the first evaluation see all sinks. Fixed-size layer sources do
    // not receive a later resize event to trigger a second evaluation.
    {
        const NetworkLock lock{network};
        app.getWorkspaceManager()->load(file, [](SourceContext) { throw; });
        for (auto* canvas : network->getProcessorsByType<CanvasProcessorWebGPU>()) {
            // With no widget, trigger the workspace's fixed resolution explicitly.
            ASSERT_TRUE(canvas->getUseCustomDimensions());
            canvas->setEvaluateWhenHidden(true);
            canvas->setCanvasSize(canvas->getCustomDimensions());
        }
    }
    bool covered = false;
    for (auto* canvas : network->getProcessorsByType<CanvasProcessorWebGPU>()) {
        const auto sources = util::getPredecessors(canvas);
        covered |= canvas->getClassIdentifier() == id ||
                   std::ranges::any_of(sources,
                                       [&](Processor* p) { return p->getClassIdentifier() == id; });
        checkCanvas(*canvas, directory);
    }
    EXPECT_TRUE(covered) << "The processor under test must contribute to a canvas";
}

TEST_F(WebGPURegression, RegisteredProcessorWorkspaces) {
    for (const auto* moduleName : {"WebGPU", "BaseWebGPU"}) {
        const auto* module = app->getModuleByIdentifier(moduleName);
        ASSERT_NE(module, nullptr);
        const auto processors = module->getProcessors();
        ASSERT_FALSE(processors.empty());
        for (const auto* factory : processors) {
            checkWorkspace(*app, *module, factory->getClassIdentifier());
            app->getWorkspaceManager()->clear();
        }
    }
}

}  // namespace
}  // namespace inviwo::webgpu
