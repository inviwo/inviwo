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
#include <inviwo/core/datastructures/volume/volumeram.h>
#include <inviwo/core/io/datawriter.h>
#include <inviwo/core/network/networklock.h>
#include <inviwo/core/network/workspacemanager.h>
#include <inviwo/core/properties/eventproperty.h>
#include <inviwo/core/properties/transferfunctionproperty.h>
#include <inviwo/core/interaction/events/mouseevent.h>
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
#include <QWheelEvent>
#include <QWindow>

#include <cmath>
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

#ifdef IVW_TEST_WEBGPU_EXPORT
void checkLinkedSlices(InviwoApplication& app, CanvasProcessorWebGPU& canvas,
                       webgpu::Runtime& runtime) {
    auto* network = app.getProcessorNetwork();
    auto* ray = network->getProcessorByIdentifier("Raycaster");
    auto* tornado = network->getProcessorByIdentifier("Tornado");
    auto* speed = network->getProcessorByIdentifier("Speed");
    auto* xy = network->getProcessorByIdentifier("SliceZ");
    ASSERT_TRUE(ray && tornado && speed && xy);
    auto& query = *xy->getProperty<BoolCompositeProperty>("sampleQuery");
    ASSERT_TRUE(query.isChecked());
    auto* widget = dynamic_cast<CanvasProcessorWidget*>(canvas.getProcessorWidget());
    ASSERT_NE(widget, nullptr);
    auto* window = dynamic_cast<QWindow*>(widget->getCanvas());
    ASSERT_NE(window, nullptr);
    const auto checkSample = [&](ivec3 position) {
        EXPECT_EQ(query.getProperty<IntVec3Property>("samplePosition")->get(), position);
        // Compute the expected speed from the original CPU vector field. The
        // derived scalar volume should have no RAM representation.
        const auto input = dynamic_cast<VolumeOutport&>(*tornado->getOutport("volume")).getData();
        const auto result =
            dynamic_cast<VolumeOutport&>(*speed->getOutport("outputVolume")).getData();
        ASSERT_TRUE(input && result);
        ASSERT_TRUE(input->hasRepresentation<VolumeRAM>());
        EXPECT_FALSE(result->hasRepresentation<VolumeRAM>());
        const auto expected =
            glm::length(input->getRepresentation<VolumeRAM>()->getAsDVec3(size3_t{position - 1}));
        const auto raw = query.getProperty<FloatVec4Property>("volumeSample")->get();
        EXPECT_NEAR(raw.x, expected, 1e-6);
        EXPECT_EQ(query.getProperty<FloatVec4Property>("normalizedSample")->get(), raw);
    };
    const auto checkVoxel = [&](ivec3 position) {
        for (const auto* id : {"SliceX", "SliceY", "SliceZ"}) {
            SCOPED_TRACE(id);
            auto* slice = network->getProcessorByIdentifier(id);
            ASSERT_NE(slice, nullptr);
            EXPECT_EQ(slice->getProperty<IntProperty>("sliceX")->get(), position.x);
            EXPECT_EQ(slice->getProperty<IntProperty>("sliceY")->get(), position.y);
            EXPECT_EQ(slice->getProperty<IntProperty>("sliceZ")->get(), position.z);
        }
        checkSample(position);
    };
    checkVoxel({48, 48, 48});
    const auto warm = runtime.transferStats();
    widget->setDimensions({768, 576});
    ASSERT_TRUE(waitFor([&]() {
        app.processFront();
        return canvas.getImage() && canvas.getImage()->getDimensions() == size2_t{768, 576} &&
               runtime.transferStats().presentations > warm.presentations;
    }));
    auto& rays = dynamic_cast<ImageOutport&>(*ray->getOutport("outport"));
    const auto original = rays.getData();
    const auto toWindow = [&](int x, int y) {
        // Map physical image pixels to Qt's logical, top-left window coordinates.
        return QPointF{x * (window->width() - 1) / 767.0,
                       (575 - y) * (window->height() - 1) / 575.0};
    };
    const auto click = [&](int x, int y) {
        const auto point = toWindow(x, y);
        const auto previous = canvas.getImage();
        for (const auto type : {QEvent::MouseButtonPress, QEvent::MouseButtonRelease}) {
            const auto buttons = type == QEvent::MouseButtonPress ? Qt::LeftButton : Qt::NoButton;
            QMouseEvent event{type, point, point, Qt::LeftButton, buttons, Qt::NoModifier};
            QApplication::sendEvent(window, &event);
        }
        ASSERT_TRUE(waitFor([&]() {
            app.processFront();
            return canvas.getImage() && canvas.getImage() != previous;
        }));
    };
    // Each 384 x 288 cell displays 96 x 96 voxels. Select in XY, then
    // the rotated and flipped XZ plane, then YZ. Preserve the third index.
    click(481, 475);
    checkVoxel({25, 63, 48});
    click(669, 61);
    checkVoxel({72, 63, 21});
    click(161, 151);
    checkVoxel({72, 41, 51});
    EXPECT_EQ(rays.getData(), original);
    EXPECT_EQ(runtime.transferStats().downloads, warm.downloads);
    EXPECT_EQ(runtime.transferStats().renderPipelines, warm.renderPipelines);
    EXPECT_EQ(runtime.transferStats().voxelReadbacks - warm.voxelReadbacks, 3);
    EXPECT_EQ(runtime.transferStats().voxelBytes - warm.voxelBytes, 3 * sizeof(float));

    // Keep the indices fixed across a time step, but refresh the measured value.
    auto& index = *tornado->getProperty<IntProperty>("index");
    index.set(index.get() + 1);
    ASSERT_TRUE(waitFor([&]() {
        app.processFront();
        return canvas.getImage() && rays.getData() && rays.getData() != original;
    }));
    checkVoxel({72, 41, 51});
    EXPECT_EQ(runtime.transferStats().voxelReadbacks - warm.voxelReadbacks, 4);
    // Hovering in the XY pane reports a different voxel without changing
    // the linked selection or rendering a new image.
    auto& selection = *xy->getProperty<CompositeProperty>("pickGroup");
    selection.getProperty<BoolProperty>("posPicking")->set(false);
    app.processFront();
    const auto displayed = canvas.getImage();
    ASSERT_TRUE(displayed);
    const auto point = toWindow(481, 475);
    QMouseEvent move{QEvent::MouseMove, point, point, Qt::NoButton, Qt::NoButton, Qt::NoModifier};
    QApplication::sendEvent(window, &move);
    app.processFront();
    checkSample({25, 63, 51});
    EXPECT_EQ(xy->getProperty<IntProperty>("sliceX")->get(), 72);
    EXPECT_EQ(xy->getProperty<IntProperty>("sliceY")->get(), 41);
    EXPECT_EQ(canvas.getImage(), displayed);
    EXPECT_EQ(runtime.transferStats().voxelReadbacks - warm.voxelReadbacks, 5);

    // Recolor just the hovered pane. Check the mapped pixel in the final grid
    // and make sure the raw sample survives the display change.
    const auto gray = displayed->readPixel({481, 475}, LayerType::Color);
    const auto currentRaycast = rays.getData();
    const auto beforeMapping = runtime.transferStats();
    {
        const NetworkLock lock{xy};
        auto& group = *xy->getProperty<BoolCompositeProperty>("tfGroup");
        group.getProperty<TransferFunctionProperty>("transferFunction")
            ->set(TransferFunction{{{.pos = 0.0, .color = {0, 0, 1, 0.25f}},
                                    {.pos = 1.0, .color = {1, 0, 0, 0.25f}}}});
        group.getProperty<FloatProperty>("alphaOffset")->set(0.5f);
        group.setChecked(true);
    }
    ASSERT_TRUE(waitFor([&]() {
        app.processFront();
        return canvas.getImage() && canvas.getImage() != displayed;
    }));
    const auto mapped = canvas.getImage()->readPixel({481, 475}, LayerType::Color);
    EXPECT_NEAR(mapped.r, gray.r, 1);
    EXPECT_EQ(mapped.g, 0);
    EXPECT_NEAR(mapped.b, 255 - gray.r, 1);
    EXPECT_EQ(mapped.a, 191);
    checkSample({25, 63, 51});
    EXPECT_EQ(rays.getData(), currentRaycast);
    EXPECT_EQ(runtime.transferStats().uploads - beforeMapping.uploads, 1);
    EXPECT_EQ(runtime.transferStats().voxelReadbacks, beforeMapping.voxelReadbacks);
    EXPECT_EQ(runtime.transferStats().downloads, warm.downloads);
}

void checkComparison(InviwoApplication& app, CanvasProcessorWebGPU& canvas,
                     webgpu::Runtime& runtime) {
    auto* network = app.getProcessorNetwork();
    auto* compare = network->getProcessorByIdentifier("Compare");
    auto* slice = network->getProcessorByIdentifier("Slice");
    auto* ray = network->getProcessorByIdentifier("Raycaster");
    ASSERT_TRUE(compare && slice && ray);
    auto& split = *compare->getProperty<FloatProperty>("splitPosition");
    auto& plane = *slice->getProperty<IntProperty>("sliceZ");
    auto& rays = dynamic_cast<ImageOutport&>(*ray->getOutport("outport"));
    const auto original = rays.getData();
    const auto before = runtime.transferStats();
    auto* widget = dynamic_cast<CanvasProcessorWidget*>(canvas.getProcessorWidget());
    ASSERT_NE(widget, nullptr);
    auto* window = dynamic_cast<QWindow*>(widget->getCanvas());
    ASSERT_NE(window, nullptr);
    const auto point = [window](double x, double y) {
        return QPointF{x * (window->width() - 1), y * (window->height() - 1)};
    };
    const auto send = [&](QEvent::Type type, double x, Qt::MouseButtons buttons) {
        const auto p = point(x, 0.5);
        const auto button = type == QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton;
        QMouseEvent event{type, p, p, button, buttons, Qt::NoModifier};
        QApplication::sendEvent(window, &event);
        app.processFront();
    };
    const auto id = canvas.getImage()->readPixel({256, 256}, LayerType::Picking);
    ASSERT_NE(id, dvec4(0));
    ASSERT_FLOAT_EQ(split.get(), 0.5f);
    send(QEvent::MouseMove, 0.5, Qt::NoButton);
    send(QEvent::MouseButtonPress, 0.5, Qt::LeftButton);
    send(QEvent::MouseMove, 0.25, Qt::LeftButton);
    send(QEvent::MouseButtonRelease, 0.25, Qt::NoButton);
    ASSERT_NEAR(split.get(), 0.25f, 0.001f);
    ASSERT_TRUE(waitFor([&]() {
        app.processFront();
        return canvas.getImage() &&
               canvas.getImage()->readPixel({128, 256}, LayerType::Picking) == id;
    }));
    EXPECT_EQ(canvas.getImage()->readPixel({256, 256}, LayerType::Picking), dvec4(0));
    const auto p = point(0.84375, 0.84375);
    QWheelEvent wheel{p, p, {}, {0, -120}, Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false};
    QApplication::sendEvent(window, &wheel);
    app.processFront();
    EXPECT_EQ(plane.get(), 47);
    EXPECT_EQ(rays.getData(), original);
    EXPECT_EQ(runtime.transferStats().downloads, before.downloads);
    EXPECT_EQ(runtime.transferStats().renderPipelines, before.renderPipelines);
}

void checkViews(InviwoApplication& app, CanvasProcessorWebGPU& canvas, webgpu::Runtime& runtime) {
    auto* network = app.getProcessorNetwork();
    auto* left = network->getProcessorByIdentifier("Raycaster");
    auto* right = network->getProcessorByIdentifier("Slice");
    auto* scaling = network->getProcessorByIdentifier("Scaling");
    auto* layout = network->getProcessorByIdentifier("Views");
    ASSERT_TRUE(left && right && scaling && layout);
    auto* widget = dynamic_cast<CanvasProcessorWidget*>(canvas.getProcessorWidget());
    ASSERT_NE(widget, nullptr);
    auto* window = dynamic_cast<QWindow*>(widget->getCanvas());
    ASSERT_NE(window, nullptr);
    const auto dimensions = [](Processor* p) {
        return dynamic_cast<ImageOutport&>(*p->getOutport("outport")).getDimensions();
    };
    EXPECT_EQ(dimensions(left), size2_t(384));
    EXPECT_EQ(dimensions(right), size2_t(96));
    EXPECT_EQ(dimensions(scaling), size2_t(384));

    const auto warm = runtime.transferStats();
    // Keep an odd width per pane when possible. A 2x display with
    // QT_SCALE_FACTOR=2 can only represent multiples of four physical pixels.
    const int width = std::fmod(642.0, window->devicePixelRatio()) == 0.0 ? 642 : 640;
    widget->setDimensions({width, 320});
    ASSERT_TRUE(waitFor([&]() {
        app.processFront();
        return canvas.getImage() && canvas.getImage()->getDimensions() == size2_t{width, 320} &&
               window->width() * window->devicePixelRatio() == width &&
               window->height() * window->devicePixelRatio() == 320 &&
               runtime.transferStats().presentations > warm.presentations;
    }));
    EXPECT_EQ(dimensions(left), size2_t(width / 2, 320));
    EXPECT_EQ(dimensions(scaling), size2_t(width / 2, 320));
    EXPECT_EQ(dimensions(right), size2_t(96));
    // Move the divider and replace the saved absolute size with relative scaling.
    const uvec2 sliceSize{(width - 240) / 2, 160};
    layout->getProperty<FloatProperty>("verticalSplitter")->set(0.375f);
    scaling->getProperty<OptionPropertyDouble>("scalingFactor")->setSelectedIdentifier("two");
    ASSERT_TRUE(waitFor([&]() {
        app.processFront();
        return dimensions(left) == size2_t{240, 320} &&
               dimensions(scaling) == size2_t{width - 240, 320} &&
               dimensions(right) == size2_t{sliceSize} && canvas.getImage();
    }));

    struct Hit {
        Processor* source = nullptr;
        dvec2 position{0};
        uvec2 size{0};
        int count = 0;
    };
    auto hit = std::make_shared<Hit>();
    for (auto* source : {left, right}) {
        source->addProperty(std::make_unique<EventProperty>(
            "viewProbe", "View probe",
            [hit, source](Event* e) {
                const auto* mouse = e->getAs<MouseEvent>();
                *hit = Hit{source, mouse->pos(), mouse->canvasSize(), hit->count + 1};
                e->markAsUsed();
            },
            MouseButton::None, MouseState::Move));
    }
    const auto move = [&](QPointF pixel, Processor* source, uvec2 size, dvec2 pos) {
        const QPointF p{pixel.x() * (window->width() - 1) / (width - 1),
                        pixel.y() * (window->height() - 1) / 319.0};
        *hit = {};
        QMouseEvent event{QEvent::MouseMove, p, p, Qt::NoButton, Qt::NoButton, Qt::NoModifier};
        QApplication::sendEvent(window, &event);
        EXPECT_EQ(hit->count, 1);
        EXPECT_EQ(hit->source, source);
        EXPECT_EQ(hit->size, size);
        EXPECT_NEAR(hit->position.x, pos.x, 1e-6);
        EXPECT_NEAR(hit->position.y, pos.y, 1e-6);
    };
    // Top-left Qt coordinates become bottom-left positions in the source image.
    move({239, 70}, left, {240, 320}, {239, 249});
    move({240, 0}, right, sliceSize, {0, 159});
    move({(width + 239) * 0.5, 159.5}, right, sliceSize, {(sliceSize.x - 1) * 0.5, 79.5});
    // Scrolling in the right pane updates the selected plane and leaves the
    // raycaster's image intact. The same slice survives a new time step.
    auto& plane = *right->getProperty<IntProperty>("sliceZ");
    ASSERT_EQ(plane.get(), 48);
    auto& rays = dynamic_cast<ImageOutport&>(*left->getOutport("outport"));
    const auto original = rays.getData();
    const auto previous = canvas.getImage();
    const QPointF point{window->width() * 0.75, window->height() * 0.5};
    QWheelEvent wheel{point, point, {}, {0, 120}, Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase,
                      false};
    QApplication::sendEvent(window, &wheel);
    ASSERT_TRUE(waitFor([&]() {
        app.processFront();
        return plane.get() == 49 && canvas.getImage() && canvas.getImage() != previous;
    }));
    EXPECT_EQ(rays.getData(), original);
    auto* tornado = network->getProcessorByIdentifier("Tornado");
    ASSERT_NE(tornado, nullptr);
    auto& index = *tornado->getProperty<IntProperty>("index");
    index.set(index.get() + 1);
    ASSERT_TRUE(waitFor([&]() {
        app.processFront();
        return rays.getData() && rays.getData() != original && canvas.getImage();
    }));
    EXPECT_EQ(plane.get(), 49);
    EXPECT_EQ(runtime.transferStats().downloads, warm.downloads);
    EXPECT_EQ(runtime.transferStats().renderPipelines, warm.renderPipelines);
}
#endif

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
    // macOS may suspend updates to a window obscured by the new GL canvas.
    qt->raise();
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

    // Load each shipped workspace, then save and reopen a copy using the core serializer.
    const auto* base = app.getModuleByIdentifier("BaseWebGPU");
    ASSERT_NE(base, nullptr);
    auto* workspace = app.getWorkspaceManager();
    struct Example {
        std::string name;
        const char* outputVariable;
        size_t processors;
        size_t connections;
        size2_t size;
        void (*interaction)(InviwoApplication&, CanvasProcessorWebGPU&, webgpu::Runtime&);
    };
    const Example examples[] = {
        {"webgpu-tornado", "IVW_WEBGPU_TORNADO_PNG", 5, 4, {512, 512}, nullptr},
        {"webgpu-tornado-views", "IVW_WEBGPU_VIEWS_PNG", 9, 9, {768, 384}, checkViews},
        {"webgpu-tornado-compare", "IVW_WEBGPU_COMPARE_PNG", 11, 12, {512, 512}, checkComparison},
        {"webgpu-tornado-slices", "IVW_WEBGPU_SLICES_PNG", 9, 11, {576, 576}, checkLinkedSlices}};
    for (const auto& [name, variable, processors, connections, size, interaction] : examples) {
        const auto example = base->getPath() / "data/workspaces" / (name + ".inv");
        const auto copy =
            std::filesystem::path{directory.path().toStdString()} / (name + "-copy.inv");
        std::shared_ptr<Layer> reference;
        for (const auto& path : {example, copy}) {
            SCOPED_TRACE(path.filename().string());
            const auto initial = runtime.transferStats();
            workspace->load(path);
            ASSERT_EQ(network->getProcessors().size(), processors);
            ASSERT_EQ(network->getConnections().size(), connections);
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
            ASSERT_EQ(result->getDimensions(), size);
            ASSERT_EQ(result->getDataFormat(), DataVec4UInt8::get());
            EXPECT_GT(runtime.transferStats().dispatches, initial.dispatches);
            const auto tiled = interaction == checkLinkedSlices;
            const size2_t corner{0, tiled ? size.y - 1 : 0};
            EXPECT_EQ(result->readPixel(corner, LayerType::Color), dvec4(7, 11, 23, 255));
            // A successful presentation of only the background must fail this test.
            const auto center = tiled ? size2_t{size.x / 4, 3 * size.y / 4} : size2_t{size.y / 2};
            EXPECT_GT(result->readPixel(center, LayerType::Color).r, 32);
            EXPECT_LT(result->readPixel(center, LayerType::Depth).x, 1.0);
            if (interaction == checkViews) {
                EXPECT_GT(result->readPixel({576, 192}, LayerType::Color).r, 180);
                EXPECT_EQ(result->readPixel({576, 192}, LayerType::Depth).x, 1.0);
            } else if (interaction == checkComparison) {
                const auto gray = result->readPixel({300, 360}, LayerType::Color);
                EXPECT_GT(gray.r, 32);
                EXPECT_EQ(gray.r, gray.g);
                EXPECT_EQ(gray.g, gray.b);
                EXPECT_GT(result->readPixel({420, 80}, LayerType::Color).r, 180);
                EXPECT_EQ(result->readPixel({420, 80}, LayerType::Depth).x, 1.0);
            }
            EXPECT_EQ(runtime.transferStats().downloads, initial.downloads);
            if (path == example) {
                workspace->save(copy);
                const auto png = tornado->exportFile(
                    directory.path().toStdString(), name,
                    {FileExtension{"png", "Portable Network Graphics"}}, Overwrite::No);
                ASSERT_TRUE(png);
                reference = PNGLayerReader{}.readData(*png);
                if (const auto* output = std::getenv(variable)) {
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
            if (interaction && path == copy) interaction(app, *tornado, runtime);
            network->clear();
        }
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
