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

#include <inviwo/webgpuqt/webgpuqtmodulesharedlibrary.h>
#include <inviwo/webgpu/webgpumodulesharedlibrary.h>
#include <inviwo/webgpu/webgpumodule.h>
#include <inviwo/webgpu/webgpuruntime.h>
#include <inviwo/webgpu/canvasprocessorwebgpu.h>
#include <inviwo/webgpu/image/imagewebgpu.h>
#include <inviwo/webgpu/image/layerwebgpu.h>
#include <inviwo/webgpu/rendering/renderpass.h>
#include <modules/qtwidgets/qtwidgetsmodulesharedlibrary.h>
#ifdef IVW_TEST_WEBGPU_EXPORT
#include <modules/base/basemodulesharedlibrary.h>
#include <inviwo/basewebgpu/basewebgpumodulesharedlibrary.h>
#include <inviwo/basewebgpu/processors/imageprocessors.h>
#include <inviwo/png/pngmodulesharedlibrary.h>
#include <inviwo/png/pngreader.h>
#include <inviwo/core/datastructures/image/layerram.h>
#include <inviwo/core/datastructures/volume/volume.h>
#include <inviwo/core/io/datawriter.h>
#include <inviwo/core/network/workspacemanager.h>
#include <inviwo/core/util/fileextension.h>
#include <QTemporaryDir>
#endif
#ifdef IVW_TEST_WEBGPU_GLQT
#include <modules/opengl/openglmodulesharedlibrary.h>
#include <modules/opengl/canvasprocessorgl.h>
#include <modules/openglqt/openglqtmodulesharedlibrary.h>
#endif

#include <inviwo/core/common/coremodulesharedlibrary.h>
#include <inviwo/core/common/inviwoapplication.h>
#include <inviwo/core/common/inviwomodulefactoryobject.h>
#include <inviwo/core/datastructures/image/image.h>
#include <inviwo/core/interaction/events/pickingevent.h>
#include <inviwo/core/interaction/pickingmapper.h>
#include <inviwo/core/network/processornetwork.h>
#include <inviwo/core/processors/canvasprocessorwidget.h>
#include <inviwo/core/util/canvas.h>
#include <inviwo/core/util/logcentral.h>

#include <warn/push>
#include <warn/ignore/all>
#include <gtest/gtest.h>
#include <warn/pop>
#include <QApplication>
#include <QElapsedTimer>
#include <QMouseEvent>
#include <QSurfaceFormat>
#include <QThread>
#include <QWidget>
#include <QWindow>

#include <cstdlib>
#include <cstring>
#include <iostream>

namespace inviwo {
namespace {

bool waitFor(auto&& ready) {
    QElapsedTimer timer;
    timer.start();
    while (!ready() && timer.elapsed() < 4000) {
        QApplication::processEvents();
        QThread::msleep(5);
    }
    return ready();
}

TEST(WebGPUQt, PresentLayersAndResize) {
    LogCentral logger;
    LogCentral::init(&logger);
    InviwoApplication app{"Inviwo-Integrationtests-WebGPUQt"};
    app.resizePool(0);
    std::vector<std::unique_ptr<InviwoModuleFactoryObject>> modules;
    modules.emplace_back(createInviwoCore());
    modules.emplace_back(createQtWidgetsModule());
#ifdef IVW_TEST_WEBGPU_GLQT
    modules.emplace_back(createOpenGLModule());
    modules.emplace_back(createOpenGLQtModule());
#endif
    modules.emplace_back(createWebGPUModule());
    modules.emplace_back(createWebGPUQtModule());
#ifdef IVW_TEST_WEBGPU_EXPORT
    modules.emplace_back(createBaseModule());
    modules.emplace_back(createBaseWebGPUModule());
    modules.emplace_back(createpngModule());
#endif
    app.registerModules(std::move(modules));
    auto* module = dynamic_cast<WebGPUModule*>(app.getModuleByIdentifier("WebGPU"));
    ASSERT_NE(module, nullptr);
    auto& runtime = module->getRuntime();
    const auto info = runtime.info();
    const auto* required = std::getenv("IVW_WEBGPU_REQUIRE_ADAPTER");
    if (info.status == webgpu::Status::Unavailable &&
        (!required || std::string_view{required} != "1")) {
        GTEST_SKIP() << info.message;
    }
    ASSERT_EQ(info.status, webgpu::Status::Ready) << info.message;
    ASSERT_NE(app.getModuleByIdentifier("WebGPUQt"), nullptr);
    auto* network = app.getProcessorNetwork();
    auto* proc = network->addProcessor(std::make_shared<CanvasProcessorWebGPU>(&app));
    auto* widget = dynamic_cast<CanvasProcessorWidget*>(proc->getProcessorWidget());
    ASSERT_NE(widget, nullptr);
    auto* qt = dynamic_cast<QWidget*>(widget);
    ASSERT_NE(qt, nullptr);
    widget->setDimensions({240, 160});
    widget->setVisible(true);
    auto* canvas = widget->getCanvas();
    ASSERT_NE(canvas, nullptr);
    auto hidden = canvas->createHiddenCanvas();
    EXPECT_EQ(hidden->contextId(), canvas->contextId());
    auto image = std::make_shared<Image>(size2_t{37, 23});
    auto& target = *image->getEditableRepresentation<ImageWebGPU>();
    webgpu::render({target.editableLayer(LayerType::Color), &target.editableLayer(LayerType::Depth),
                    &target.editableLayer(LayerType::Picking)},
                   {.label = "Qt test image", .shader = {}, .clearColor = {0.1f, 0.3f, 0.8f, 1}});
    ASSERT_TRUE(waitFor([&]() { return runtime.transferStats().presentations > 0; }));
    const auto frame = [&](LayerType type) {
        const auto count = runtime.transferStats().presentations;
        canvas->render(image, type);
        return waitFor([&]() { return runtime.transferStats().presentations > count; });
    };
    ASSERT_TRUE(frame(LayerType::Color));
    ASSERT_TRUE(frame(LayerType::Depth));
    ASSERT_TRUE(frame(LayerType::Picking));
    const auto warm = runtime.transferStats();
    ASSERT_TRUE(frame(LayerType::Color));
    EXPECT_EQ(runtime.transferStats().renderPipelines, warm.renderPipelines);
    widget->setDimensions({384, 256});
    ASSERT_TRUE(waitFor([&]() {
        return runtime.transferStats().surfaceConfigurations > warm.surfaceConfigurations;
    }));
    ASSERT_TRUE(frame(LayerType::Color));
    EXPECT_EQ(widget->getDimensions(), ivec2(384, 256));
    EXPECT_EQ(runtime.transferStats().downloads, 0);
    EXPECT_EQ(runtime.transferStats().renderPipelines, warm.renderPipelines);
    {
        // Qt sends positions in logical pixels from the top left. The stored
        // image is a different size and has its origin at the bottom left.
        auto* window = dynamic_cast<QWindow*>(canvas);
        ASSERT_NE(window, nullptr);
        size_t picked = 0;
        double depth = 1.0;
        PickingMapper mapper{proc, 1, [&](PickingEvent* event) {
                                 picked = event->getGlobalPickingId();
                                 depth = event->getDepth();
                                 event->markAsUsed();
                             }};
        const vec4 color{mapper.getColor(), 1.0f};
        constexpr std::string_view code = R"(
            @group(0) @binding(0) var<uniform> id: vec4f;
            struct Result {
                @location(0) color: vec4f,
                @location(1) picking: vec4f,
                @builtin(frag_depth) depth: f32,
            }
            @fragment fn fragment(@builtin(position) pos: vec4f) -> Result {
                if (pos.x>18.0 || pos.y<12.0) { discard; }
                return Result(vec4f(0,1,0,1),id,0.25);
            }
        )";
        webgpu::render(
            {target.editableLayer(LayerType::Color), &target.editableLayer(LayerType::Depth),
             &target.editableLayer(LayerType::Picking)},
            {.label = "Qt test picking",
             .shader = code,
             .uniforms = std::as_bytes(std::span{&color, 1})});
        ASSERT_TRUE(frame(LayerType::Color));
        const auto count = runtime.transferStats().pixelReadbacks;
        const QPointF point{window->width() * 0.25, window->height() * 0.25};
        QMouseEvent move{QEvent::MouseMove, point,        point,
                         Qt::NoButton,      Qt::NoButton, Qt::NoModifier};
        QApplication::sendEvent(window, &move);
        EXPECT_EQ(picked, mapper.getPickingId());
        EXPECT_DOUBLE_EQ(depth, -0.5);
        EXPECT_EQ(runtime.transferStats().pixelReadbacks, count + 2);
        EXPECT_EQ(runtime.transferStats().downloads, 0);
    }
    std::cout << "WebGPU Qt pixel ratio=" << qt->devicePixelRatioF()
              << " frames=" << runtime.transferStats().presentations
              << " configurations=" << runtime.transferStats().surfaceConfigurations << '\n';
#ifdef IVW_TEST_WEBGPU_GLQT
    ASSERT_NE(app.getModuleByIdentifier("OpenGLQt"), nullptr);
    auto* gl = network->addProcessor(std::make_shared<CanvasProcessorGL>(&app));
    auto* glWidget = dynamic_cast<CanvasProcessorWidget*>(gl->getProcessorWidget());
    ASSERT_NE(glWidget, nullptr);
    glWidget->setDimensions({160, 160});
    glWidget->setVisible(true);
    // QOpenGLWidget creates its context and paints asynchronously.
    ASSERT_TRUE(waitFor([&]() {
        glWidget->getCanvas()->render(image);
        return runtime.transferStats().downloads > 0;
    }));
    EXPECT_EQ(runtime.transferStats().downloads, 1);
    ASSERT_TRUE(frame(LayerType::Color));
    EXPECT_EQ(runtime.transferStats().downloads, 1);
#endif
#ifdef IVW_TEST_WEBGPU_EXPORT
    // Let the network evaluator drive the canvas through its real input port.
    const auto before = runtime.transferStats();
    auto* redGreen = network->addProcessor(std::make_shared<webgpu::RedGreenProcessor>(&app));
    network->addConnection(redGreen->getOutport("outportRed"), proc->getInport("inport"));
    ASSERT_TRUE(waitFor([&]() {
        app.processFront();
        return proc->getImage() && proc->getImage()->getDimensions() == size2_t{384, 256} &&
               runtime.transferStats().presentations > before.presentations;
    }));
    widget->setDimensions({256, 192});
    ASSERT_TRUE(waitFor([&]() {
        app.processFront();
        return proc->getImage() && proc->getImage()->getDimensions() == size2_t{256, 192};
    }));
    EXPECT_EQ(runtime.transferStats().downloads, before.downloads);
    QTemporaryDir directory;
    ASSERT_TRUE(directory.isValid());
    const auto file =
        proc->exportFile(directory.path().toStdString(), "canvas",
                         {FileExtension{"png", "Portable Network Graphics"}}, Overwrite::No);
    ASSERT_TRUE(file);
    EXPECT_EQ(runtime.transferStats().downloads, before.downloads + 1);
    const auto saved = PNGLayerReader{}.readData(*file);
    ASSERT_EQ(saved->getDimensions(), size2_t(256, 192));
    EXPECT_EQ(saved->getRepresentation<LayerRAM>()->getAsDVec4({2, 3}), dvec4(255, 0, 0, 255));
    network->clear();

    // Load the shipped workspace, then save and reopen a copy using the core serializer.
    const auto* base = app.getModuleByIdentifier("BaseWebGPU");
    ASSERT_NE(base, nullptr);
    auto* workspace = app.getWorkspaceManager();
    const auto example = base->getPath() / "data/workspaces/webgpu-tornado.inv";
    const auto copy = std::filesystem::path{directory.path().toStdString()} / "copy.inv";
    std::shared_ptr<Layer> reference;
    for (const auto& path : {example, copy}) {
        SCOPED_TRACE(path.filename().string());
        const auto initial = runtime.transferStats();
        workspace->load(path);
        ASSERT_EQ(network->getProcessors().size(), 5);
        ASSERT_EQ(network->getConnections().size(), 4);
        auto* tornado =
            dynamic_cast<CanvasProcessorWebGPU*>(network->getProcessorByIdentifier("Canvas"));
        ASSERT_NE(tornado, nullptr);
        ASSERT_TRUE(waitFor([&]() {
            app.processFront();
            return tornado->getImage() &&
                   runtime.transferStats().presentations > initial.presentations;
        }));
        const auto result = tornado->getImage();
        auto* source = network->getProcessorByIdentifier("Tornado");
        ASSERT_NE(source, nullptr);
        auto field = dynamic_cast<VolumeOutport&>(*source->getOutport("volume")).getData();
        ASSERT_NE(field, nullptr);
        EXPECT_EQ(field->getDataFormat(), DataVec3Float32::get());
        EXPECT_EQ(field->getDimensions(), size3_t(96));
        ASSERT_EQ(result->getDimensions(), size2_t(512, 512));
        ASSERT_EQ(result->getDataFormat(), DataVec4UInt8::get());
        EXPECT_GT(runtime.transferStats().dispatches, initial.dispatches);
        EXPECT_EQ(result->readPixel({0, 0}, LayerType::Color), dvec4(7, 11, 23, 255));
        // A successful presentation of only the background must fail this test.
        EXPECT_GT(result->readPixel({256, 256}, LayerType::Color).r, 32);
        EXPECT_LT(result->readPixel({256, 256}, LayerType::Depth).x, 1.0);
        EXPECT_EQ(runtime.transferStats().downloads, initial.downloads);
        if (path == example) {
            workspace->save(copy);
            const auto png = tornado->exportFile(
                directory.path().toStdString(), "webgpu-tornado",
                {FileExtension{"png", "Portable Network Graphics"}}, Overwrite::No);
            ASSERT_TRUE(png);
            reference = PNGLayerReader{}.readData(*png);
            if (const auto* output = std::getenv("IVW_WEBGPU_TORNADO_PNG")) {
                std::filesystem::copy_file(*png, output,
                                           std::filesystem::copy_options::overwrite_existing);
            }
        }
        // Compare the decoded export to the original and the re-evaluated saved workspace.
        // This is the first full readback on the copy. The original reuses the export's RAM.
        ASSERT_NE(reference, nullptr);
        ASSERT_EQ(reference->getDimensions(), result->getDimensions());
        ASSERT_EQ(reference->getDataFormat(), result->getDataFormat());
        const auto* expected = reference->getRepresentation<LayerRAM>()->getData();
        const auto* actual = result->getColorLayer()->getRepresentation<LayerRAM>()->getData();
        const auto dims = result->getDimensions();
        const auto bytes = dims.x * dims.y * result->getDataFormat()->getSizeInBytes();
        EXPECT_EQ(std::memcmp(expected, actual, bytes), 0);
        EXPECT_EQ(runtime.transferStats().downloads, initial.downloads + 1);
        network->clear();
    }
#endif
    network->clear();
}

}  // namespace
}  // namespace inviwo

int main(int argc, char** argv) {
    ::testing::InitGoogleTest(&argc, argv);
    QApplication::setAttribute(Qt::AA_ShareOpenGLContexts);
    QSurfaceFormat format;
    format.setVersion(4, 1);
    format.setProfile(QSurfaceFormat::CoreProfile);
    QSurfaceFormat::setDefaultFormat(format);
    QApplication application{argc, argv};
    return RUN_ALL_TESTS();
}
