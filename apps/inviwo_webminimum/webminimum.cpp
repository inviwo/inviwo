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

#include <inviwo/core/common/inviwoapplication.h>
#include <inviwo/core/common/modulemanager.h>
#include <inviwo/core/interaction/events/mouseevent.h>
#include <inviwo/core/interaction/events/wheelevent.h>
#include <inviwo/core/network/networklock.h>
#include <inviwo/core/network/processornetwork.h>
#include <inviwo/core/network/processornetworkobserver.h>
#include <inviwo/core/network/processornetworkevaluator.h>
#include <inviwo/core/network/workspacemanager.h>
#include <inviwo/core/processors/poolprocessor.h>
#include <inviwo/core/properties/fileproperty.h>
#include <inviwo/core/properties/multifileproperty.h>
#include <inviwo/core/util/consolelogger.h>
#include <inviwo/core/util/exception.h>
#include <inviwo/core/util/logcentral.h>
#include <inviwo/sys/moduleregistration.h>
#include <inviwo/webgpu/canvasprocessorwebgpu.h>
#include <inviwo/webgpu/image/layerwebgpu.h>
#include <inviwo/webgpu/rendering/surface.h>
#include <inviwo/webgpu/webgpumodule.h>
#include <inviwo/webgpu/webgpuruntime.h>

#include <emscripten/emscripten.h>
#include <emscripten/html5.h>

#include <fmt/format.h>

#include <exception>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#ifdef IVW_WEB_NETWORK_EDITOR
#include "webeditor.h"
#endif

#ifdef IVW_WEB_PROPERTY
#include <inviwo/core/properties/propertywidgetfactory.h>
#include <inviwo/core/properties/transferfunctionproperty.h>
#include <inviwo/core/util/stdextensions.h>
#include <inviwo/qt/applicationbase/qtapptools.h>
#include <modules/qtwidgets/editablelabelqt.h>
#include <modules/qtwidgets/properties/propertywidgetqt.h>
#include <modules/qtwidgets/properties/tfpropertywidgetqt.h>
#include <modules/qtwidgets/tf/tfeditorview.h>

#include <QApplication>
#include <QHBoxLayout>
#include <QLabel>
#include <QMenu>
#include <QPushButton>
#include <QVBoxLayout>
#include <QWidget>
#endif

namespace inviwo {
namespace {

EM_JS(void, reportError, (const char* message),
      { Module['onViewerError'](UTF8ToString(message)); });
EM_JS(void, showCanvas, (int rows), { Module['onViewerReady'](rows); });
EM_JS_DEPS(browserFiles, "$stringToNewUTF8");
EM_JS(char*, fileArgument, (int i), { return stringToNewUTF8(Module['fileArguments'][i]); });
EM_JS(void, fileTarget, (const char* path, const char* name, bool many, bool directory), {
    Module['fileTargets'].push({
        path : UTF8ToString(path),
        name : UTF8ToString(name),
        many : !!many,
        directory : !!directory
    });
});
EM_JS(void, fileError, (const char* message), { Module['fileError'](UTF8ToString(message)); });

std::string fileString(int i) {
    std::unique_ptr<char, decltype(&std::free)> str{fileArgument(i), &std::free};
    return str.get();
}

bool isInputFile(Property* property) {
    const auto* file = dynamic_cast<FileBase*>(property);
    return file && file->getAcceptMode() == AcceptMode::Open && !property->getReadOnly();
}
#ifdef IVW_WEB_NETWORK_EDITOR
EM_JS(void, previewStatus, (const char* message),
      { Module['onPreviewStatus'](UTF8ToString(message)); });
#elif defined(IVW_WEB_PROPERTY)
EM_JS(bool, startExpanded, (), { return window.matchMedia('(min-width: 1000px)').matches; });
EM_JS(void, editorVisible, (int open), { Module['onEditorVisible'](open); });
#endif

enum class Input { Press, Move, Release, Scroll };

class PropertyPanel {
public:
#ifdef IVW_WEB_PROPERTY
    void start() {
        // Qt shares the browser's event loop. Keep QApplication alive after
        // main returns without calling QApplication::exec().
        qt = std::make_unique<QApplication>(argc, nullptr);
        qt->setQuitOnLastWindowClosed(false);
        auto font = qt->font();
        font.setPixelSize(14);
        qt->setFont(font);
        utilqt::setStyleSheetFile(":/stylesheets/inviwo.qss");
        // Long menus must stay inside the Qt panel, even on a short screen.
        qt->setStyleSheet(qt->styleSheet() + "QMenu { menu-scrollable: 1; }");
    }

    int argc = 0;
    std::unique_ptr<QApplication> qt;
#else
    void start() {}
#endif

#if defined(IVW_WEB_PROPERTY) && !defined(IVW_WEB_NETWORK_EDITOR)
    int bind(InviwoApplication& app) {
        auto* network = app.getProcessorNetwork();
        auto* property = network->getProperty(IVW_WEB_PROPERTY);
        auto* tf =
            dynamic_cast<TransferFunctionProperty*>(network->getProperty(IVW_WEB_TF_PROPERTY));
        if (auto* selected = dynamic_cast<TransferFunctionProperty*>(property)) {
            tf = selected;
            property = nullptr;
        }
        if (property && !property->getVisible()) property = nullptr;
        if (tf && !tf->getVisible()) tf = nullptr;
        if (!property && !tf) return 0;

        window = std::make_unique<QWidget>();
        window->setProperty("bgType", "window");
        // A focused NumberWidget edits text instead of dragging the value.
        window->setFocusPolicy(Qt::StrongFocus);
        auto* layout = new QVBoxLayout(window.get());
        layout->setContentsMargins(16, 12, 16, 12);
        layout->setSpacing(8);
        layout->setSizeConstraint(QLayout::SetNoConstraint);
        if (property) addWidget(app, property, layout);
        if (tf) {
            auto* row = new QHBoxLayout();
            layout->addLayout(row);
            auto* preview = dynamic_cast<TFPropertyWidgetQt*>(addWidget(app, tf, row));
            if (!preview) throw Exception("This transfer function needs the default Qt widget");
            attachEditor(*tf, *preview, *row, *layout);
        }
        window->showFullScreen();
        window->setFocus();
        return (property != nullptr) + (tf != nullptr);
    }

    void clear() {
        // The preview owns its dialog. Detach it from the Qt layout before
        // destroying the window and the network the editor observes.
        if (editor) {
            editor->hide();
            editor->setParent(nullptr);
            editor = nullptr;
        }
        window.reset();
    }

private:
    PropertyWidgetQt* addWidget(InviwoApplication& app, Property* property, QBoxLayout* layout) {
        auto widget = util::dynamic_unique_ptr_cast<PropertyWidgetQt>(
            app.getPropertyWidgetFactory()->create(property));
        if (!widget) throw Exception("No Qt widget available for the selected property");
        layout->addWidget(widget.get(), 1);
        widget->initState();
        if (auto* label = widget->findChild<EditableLabelQt*>()) {
            const auto text = QString::fromStdString(label->getText());
            label->setMinimumWidth(label->fontMetrics().horizontalAdvance(text) + 2);
        }
        return widget.release();  // The Qt parent now owns the property widget.
    }

    void attachEditor(TransferFunctionProperty& tf, TFPropertyWidgetQt& preview, QHBoxLayout& row,
                      QVBoxLayout& layout) {
        // Reuse the preview's own editor and toggle logic. The browser has one
        // Qt screen, so keep the dock inside the panel instead of floating it.
        editor = preview.getEditorWidget();
        editor->setParent(window.get(), Qt::Widget);
        editor->setFeatures(QDockWidget::NoDockWidgetFeatures);
        editor->setTitleBarWidget(new QWidget(editor));
        editor->titleBarWidget()->setFixedHeight(0);
        editor->getEditorView()->setMinimumWidth(100);
        editor->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Ignored);
        layout.addWidget(editor, 10);
        auto* hint =
            new QLabel("Double-click to add a point. Drag to move it. Press Delete to remove it.");
        hint->setWordWrap(true);
        layout.addWidget(hint);

        auto* reset = new QPushButton("Reset");
        reset->setEnabled(!tf.getReadOnly());
        reset->setToolTip("Restore the transfer function loaded from the workspace");
        QObject::connect(reset, &QPushButton::clicked, window.get(), [&tf, original = tf.get()]() {
            const NetworkLock lock{&tf};
            tf.set(original);
        });
        auto* toggle = new QPushButton("Edit");
        reset->setStyleSheet("min-width: 3em;");
        toggle->setStyleSheet("min-width: 3em;");
        QObject::connect(toggle, &QPushButton::clicked, editor,
                         [this]() { editor->setVisible(!editor->isVisible()); });
        QObject::connect(editor, &QDockWidget::visibilityChanged, window.get(),
                         [toggle, reset, hint](bool open) {
                             toggle->setText(open ? "Close" : "Edit");
                             reset->setVisible(open);
                             hint->setVisible(open);
                             editorVisible(open);
                         });
        row.addWidget(reset);
        row.addWidget(toggle);
        const bool open = startExpanded();
        reset->setVisible(open);
        hint->setVisible(open);
        editor->setVisible(open);
    }

    std::unique_ptr<QWidget> window;
    TFPropertyDialog* editor = nullptr;
#else
    int bind(InviwoApplication&) { return 0; }
    void clear() {}
#endif
};

class Viewer : public ProcessorNetworkObserver {
public:
    ~Viewer() {
#ifdef IVW_WEB_NETWORK_EDITOR
        if (editor) app->getWorkspaceManager()->clear();
#endif
        panel.clear();
    }

    void start() {
        LogCentral::init(&logger);
        console->useColor = false;
        logger.registerLogger(console);
        panel.start();
        app = std::make_unique<InviwoApplication>("Inviwo Web");
        app->registerModules(getModuleList());
        auto* module = app->getModuleManager().getModuleByType<WebGPUModule>();
        if (!module) throw Exception("Could not load the WebGPU module");
        runtime = &module->getRuntime();
#ifdef IVW_WEB_NETWORK_EDITOR
        // The scene observes the live network from the first processor onward
        // and reports evaluation errors on the affected processor.
        editor = std::make_unique<WebEditor>(*app);
        app->getProcessorNetwork()->addObserver(this);
#else
        app->getProcessorNetworkEvaluator()->setExceptionHandler(
            [this](Processor* processor, EvaluationType type, SourceContext context) {
                if (!evaluationError) evaluationError = std::current_exception();
                StandardEvaluationErrorHandler{}(processor, type, context);
            });
#endif
    }

    void requestLoad() {
        workspace = fileString(0);
        pendingLoad = true;
    }

    void downloadsChanged(int pending, bool completed) {
        pendingDownloads = pending;
        if (completed) retryDownloads = true;
    }

    void listFileTargets() const {
        if (pendingLoad) return;
        for (auto* processor : app->getProcessorNetwork()->getProcessors()) {
            for (auto* p : processor->getPropertiesRecursive()) {
                if (!isInputFile(p) || !p->getVisible()) continue;
                const auto* file = dynamic_cast<FileBase*>(p);
                const auto name =
                    fmt::format("{} · {}", processor->getDisplayName(), p->getDisplayName());
                fileTarget(p->getPath().data(), name.c_str(),
                           dynamic_cast<MultiFileProperty*>(p) != nullptr,
                           file->getFileMode() == FileMode::Directory);
            }
        }
    }

    bool assignFiles(int count) {
        try {
            if (pendingLoad || count < 1) return false;
            auto* network = app->getProcessorNetwork();
            const NetworkLock lock{network};
            // Resolve the target again. The network can change while the chooser is open.
            auto* property = network->getProperty(fileString(0));
            if (!isInputFile(property)) throw Exception("Choose an editable file property.");
            std::vector<std::filesystem::path> paths;
            for (int i = 1; i <= count; ++i) paths.emplace_back(fileString(i));
            if (auto* file = dynamic_cast<FileProperty*>(property)) {
                if (paths.size() != 1) throw Exception("Choose a single file.");
                if (file->get() == paths.front()) {
                    // A re-import can replace data at the same virtual path.
                    file->propertyModified();
                } else {
                    file->set(paths.front());
                }
            } else if (auto* files = dynamic_cast<MultiFileProperty*>(property)) {
                if (files->get() == paths) {
                    files->propertyModified();
                } else {
                    files->set(paths);
                }
            } else {
                throw Exception("Unsupported file property.");
            }
            dirty = true;
#ifdef IVW_WEB_NETWORK_EDITOR
            editor->filesChanged();
#endif
            return true;
        } catch (const std::exception& e) {
            fileError(e.what());
            return false;
        }
    }

#ifdef IVW_WEB_NETWORK_EDITOR
    bool save() {
        if (!editor || pendingLoad) return false;
        try {
            // Serialize relative to the workspace's actual directory, not the staging file.
            std::ofstream out;
            out.exceptions(std::ios::badbit | std::ios::failbit);
            out.open("/data/workspaces/export.inv", std::ios::binary);
            const auto reference = workspace == "/data/workspaces/viewer.inv"
                                       ? std::filesystem::path{"/files/workspace.inv"}
                                       : workspace;
            app->getWorkspaceManager()->save(out, reference, [](SourceContext) { throw; });
            out.close();
            return true;
        } catch (const std::exception& e) {
            reportError(e.what());
            return false;
        }
    }
#endif

    void frame() {
#ifndef IVW_WEB_NETWORK_EDITOR
        if (!pendingLoad && !canvas) return;
#endif
        const auto info = runtime->info();
        if (info.status == webgpu::Status::Initializing) return;
        if (info.status != webgpu::Status::Ready) {
            if (pendingLoad || shown || dirty) throw Exception(info.message);
            return;
        }

        if (pendingLoad) {
            // Let jobs finish cancellation while their processors still belong
            // to the outgoing network. Never block the browser on a worker.
            auto* network = app->getProcessorNetwork();
            if (network->runningBackgroundJobs() > 0) {
                for (auto* processor : network->getProcessorsByType<PoolProcessor>()) {
                    processor->stopJobs();
                }
                app->processFront();
                return;
            }
            retryDownloads = false;
            load();
        } else if (retryDownloads) {
            retryDownloads = false;
            dirty = true;
            // An optional inport downstream (e.g. Background) can become
            // valid while its input is waiting. Propagate invalidation again.
            auto* network = app->getProcessorNetwork();
            const NetworkLock lock{network};
            for (auto* p : network->getProcessors()) {
                if (!p->isValid() && p->isReady()) p->invalidate(InvalidationLevel::InvalidOutput);
            }
        }
        app->processFront();
#ifdef IVW_WEB_NETWORK_EDITOR
        if (canvasChanged) bindCanvas();
        if (!canvas) return;
#endif
        if (evaluationError) std::rethrow_exception(evaluationError);
        if (!dirty) return;
        if (pendingDownloads > 0 && !shown) return;
        // An image outport can allocate its layer during resize, before an
        // upstream PoolProcessor finishes. Present only evaluated data.
        const auto* layer = canvas->inport_.isReady() ? canvas->getVisibleLayer() : nullptr;
        if (!layer &&
            (pendingDownloads > 0 || app->getProcessorNetwork()->runningBackgroundJobs() > 0))
            return;
#ifdef IVW_WEB_NETWORK_EDITOR
        if (!layer) {
            previewStatus("Connect a ready image to the WebGPU canvas to see the result.");
            shown = dirty = false;
            return;
        }
#else
        if (!layer) throw Exception("The network produced no image. Check the browser console.");
#endif
        if (surface->present(layer->getRepresentation<LayerWebGPU>(), canvas->getCanvasSize())) {
            dirty = false;
            if (!shown || lastSize != canvas->getCanvasSize()) {
                if (!shown) rows = panel.bind(*app);
                shown = true;
                lastSize = canvas->getCanvasSize();
                showCanvas(rows);
            }
        }
    }

    void input(Input action, dvec2 position, double scroll) {
        if (!canvas || !shown || pendingLoad) return;
        const NetworkLock lock{canvas};
        const uvec2 size{canvas->getCanvasSize()};
        if (action == Input::Scroll) {
            WheelEvent event{MouseButtons{flags::empty},
                             KeyModifiers{flags::empty},
                             {0, scroll},
                             position,
                             size};
            canvas->propagateEvent(&event, nullptr);
        } else {
            const auto state = action == Input::Press  ? MouseState::Press
                               : action == Input::Move ? MouseState::Move
                                                       : MouseState::Release;
            const auto held = state == MouseState::Release ? MouseButton::None : MouseButton::Left;
            MouseEvent event{MouseButton::Left,          state,    held,
                             KeyModifiers{flags::empty}, position, size};
            canvas->propagateEvent(&event, nullptr);
        }
    }

    void fail(const std::exception& e) {
        panel.clear();
#ifdef IVW_WEB_NETWORK_EDITOR
        shown = dirty = canvasChanged = false;
#else
        canvas = nullptr;
#endif
        pendingLoad = false;
        reportError(e.what());
    }

private:
    void load() {
        auto* network = app->getProcessorNetwork();
        const NetworkLock lock{network};
        pendingLoad = false;
        canvas = nullptr;
        shown = false;
        dirty = true;
        evaluationError = nullptr;
        // The widget observes the property owned by the outgoing network.
        panel.clear();
        auto* workspaces = app->getWorkspaceManager();
        workspaces->clear();
        workspaces->load(workspace, [](SourceContext) { throw; });
#ifdef IVW_WEB_NETWORK_EDITOR
        editor->workspaceLoaded();
#endif
        bindCanvas();
    }

#ifdef IVW_WEB_NETWORK_EDITOR
    void onProcessorNetworkDidAddProcessor(Processor* p) override {
        if (dynamic_cast<CanvasProcessorWebGPU*>(p)) canvasChanged = true;
    }
    void onProcessorNetworkWillRemoveProcessor(Processor* p) override {
        if (p == canvas) canvas = nullptr;  // Input can arrive before the next browser frame.
        if (dynamic_cast<CanvasProcessorWebGPU*>(p)) canvasChanged = true;
    }
    void onProcessorNetworkDidAddConnection(const PortConnection&) override {
        // Disconnecting an image port releases its size request upstream. A new
        // path to the same canvas needs that request before the network unlocks.
        if (canvas) canvas->setCanvasSize(canvas->getCanvasSize());
        dirty = true;
    }
    void onProcessorNetworkDidRemoveConnection(const PortConnection&) override { dirty = true; }
#endif

    void bindCanvas() {
        auto* network = app->getProcessorNetwork();
        const NetworkLock lock{network};
        const auto canvases = network->getProcessorsByType<CanvasProcessorWebGPU>();
#ifdef IVW_WEB_NETWORK_EDITOR
        canvasChanged = false;
        shown = false;
        dirty = true;
        if (canvases.size() != 1) {
            canvas = nullptr;
            previewStatus(canvases.empty() ? "Add a WebGPU canvas to preview this network."
                                           : "Keep one WebGPU canvas to preview this network.");
            return;
        }
#else
        if (canvases.size() != 1) throw Exception("The viewer needs exactly one WebGPU canvas");
#endif
        canvas = canvases.front();
        // This host has no window widget. Enable the sink and propagate its size
        // before the network unlocks and evaluates for the first time.
        canvas->setEvaluateWhenHidden(true);
        canvas->setCanvasSize(canvas->getCanvasSize());
        change = canvas->inport_.onChangeScoped([this]() { dirty = true; });
        if (!surface) surface = std::make_unique<webgpu::Surface>(*runtime, "#canvas");
    }

    LogCentral logger;
    std::shared_ptr<ConsoleLogger> console = std::make_shared<ConsoleLogger>();
    PropertyPanel panel;
    std::unique_ptr<InviwoApplication> app;
#ifdef IVW_WEB_NETWORK_EDITOR
    std::unique_ptr<WebEditor> editor;
    bool canvasChanged = false;
#endif
    std::shared_ptr<std::function<void()>> change;
    size2_t lastSize{};
    int rows = 0;
    webgpu::Runtime* runtime = nullptr;
    CanvasProcessorWebGPU* canvas = nullptr;
    std::unique_ptr<webgpu::Surface> surface;
    std::exception_ptr evaluationError;
    std::filesystem::path workspace{"/data/workspaces/viewer.inv"};
    int pendingDownloads = 0;
    bool retryDownloads = false;
    bool pendingLoad = true;
    bool dirty = true;
    bool shown = false;
};

Viewer viewer;

}  // namespace

extern "C" EMSCRIPTEN_KEEPALIVE void reloadWorkspace() { viewer.requestLoad(); }

extern "C" EMSCRIPTEN_KEEPALIVE void downloadsChanged(int pending, bool completed) {
    viewer.downloadsChanged(pending, completed);
}
extern "C" EMSCRIPTEN_KEEPALIVE void listFileTargets() { viewer.listFileTargets(); }
extern "C" EMSCRIPTEN_KEEPALIVE bool assignFiles(int count) { return viewer.assignFiles(count); }

#ifdef IVW_WEB_NETWORK_EDITOR
extern "C" EMSCRIPTEN_KEEPALIVE bool saveWorkspace() { return viewer.save(); }
#endif

#ifdef IVW_WEB_PROPERTY
extern "C" EMSCRIPTEN_KEEPALIVE void dismissMenu() {
    if (auto* menu = qobject_cast<QMenu*>(QApplication::activePopupWidget())) {
        while (auto* parent = qobject_cast<QMenu*>(menu->parentWidget())) menu = parent;
        menu->close();
    }
}
#endif

extern "C" EMSCRIPTEN_KEEPALIVE void canvasInput(Input action, double x, double y, double scroll) {
    try {
        viewer.input(action, {x, y}, scroll);
    } catch (const std::exception& e) {
        viewer.fail(e);
    }
}

}  // namespace inviwo

int main() {
    using namespace inviwo;
    try {
        viewer.start();
        emscripten_request_animation_frame_loop(
            [](double, void*) {
                try {
                    viewer.frame();
                } catch (const std::exception& e) {
                    viewer.fail(e);
                }
                return true;
            },
            nullptr);
    } catch (const std::exception& e) {
        reportError(e.what());
        return 1;
    }
    return 0;
}
