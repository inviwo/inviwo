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

#include <inviwo/webgpuqt/webgpuqtmodule.h>
#include <inviwo/webgpu/canvasprocessorwebgpu.h>
#include <inviwo/webgpu/image/layerwebgpu.h>
#include <inviwo/webgpu/rendering/surface.h>
#include <inviwo/webgpu/webgpumodule.h>
#include <inviwo/webgpu/webgpuruntime.h>

#include <inviwo/core/common/inviwoapplication.h>
#include <inviwo/core/datastructures/image/image.h>
#include <inviwo/core/datastructures/image/layer.h>
#include <inviwo/core/interaction/events/eventpropagator.h>
#include <inviwo/core/interaction/events/resizeevent.h>
#include <inviwo/core/network/networklock.h>
#include <inviwo/core/processors/canvasprocessorwidget.h>
#include <inviwo/core/util/canvas.h>
#include <inviwo/core/util/exception.h>
#include <inviwo/core/util/logcentral.h>
#include <modules/qtwidgets/interactioneventmapperqt.h>
#include <modules/qtwidgets/inviwoqtutils.h>

#include <QApplication>
#include <QEvent>
#include <QMenu>
#include <QMoveEvent>
#include <QPlatformSurfaceEvent>
#include <QVBoxLayout>
#include <QWidget>
#include <QWindow>

#include <algorithm>
#include <cmath>
#include <memory>

namespace inviwo::webgpu {

void* metalLayer(void* nativeView, double scale, int width, int height);

namespace {

// WebGPU has no per-thread current context. A hidden canvas never creates a window.
class CanvasBridge : public Canvas {
public:
    explicit CanvasBridge(Runtime& runtime) : runtime_{runtime} {}
    void activate() override {}
    void releaseContext() override {}
    ContextID activeContext() const override { return contextId(); }
    ContextID contextId() const override { return &runtime_; }
    std::unique_ptr<Canvas> createHiddenCanvas() override {
        return std::make_unique<CanvasBridge>(runtime_);
    }
    void render(std::shared_ptr<const Image> image, LayerType layer, size_t index) override {
        image_ = std::move(image);
        pickingController_.setPickingSource(image_);
        layer_ = layer;
        index_ = index;
        update();
    }
    void update() override {}

protected:
    Runtime& runtime_;
    std::shared_ptr<const Image> image_;
    LayerType layer_ = LayerType::Color;
    size_t index_ = 0;
};

class CanvasWindow final : public QWindow, public CanvasBridge, public EventPropagator {
public:
    explicit CanvasWindow(Runtime& runtime) : CanvasBridge{runtime} {
        setSurfaceType(QSurface::MetalSurface);
    }

    void update() override {
        if (isExposed()) requestUpdate();
    }

    void propagateEvent(Event* event, Outport*) override {
        if (!propagator_) return;
        const NetworkLock lock;
        pickingController_.propagateEvent(event, propagator_);
    }

    size2_t pixels() const {
        return {std::lround(width() * devicePixelRatio()),
                std::lround(height() * devicePixelRatio())};
    }

    size2_t imageSize() const { return image_ ? image_->getDimensions() : pixels(); }

    double depth(dvec2 pos) const {
        if (!image_) return 1.0;
        const auto coord =
            size2_t{glm::clamp(pos, dvec2{0}, dvec2{1}) * dvec2{imageSize() - size2_t{1}}};
        return 2.0 * image_->readPixel(coord, LayerType::Depth).x - 1.0;
    }

    void imageMenu(QMenu& menu) const {
        if (image_) utilqt::addImageActions(menu, *image_, layer_, index_);
    }

    void resizeCanvas() {
        const auto size = pixels();
        if (!propagator_ || !size.x || !size.y) return;
        if (size != size_) {
            size_ = size;
            image_.reset();
            pickingController_.setPickingSource(nullptr);
        }
        ResizeEvent resize{size};
        propagateEvent(&resize, nullptr);
    }

protected:
    bool event(QEvent* event) override {
        if (event->type() == QEvent::PlatformSurface &&
            static_cast<QPlatformSurfaceEvent*>(event)->surfaceEventType() ==
                QPlatformSurfaceEvent::SurfaceAboutToBeDestroyed) {
            surface_.reset();
            native_ = nullptr;
        }
        if (event->type() == QEvent::UpdateRequest) {
            try {
                present();
            } catch (const std::exception& ex) {
                log::exception(ex);
            }
            return true;
        }
        const bool handled = QWindow::event(event);
        if (event->type() == QEvent::Expose || event->type() == QEvent::Resize ||
            event->type() == QEvent::DevicePixelRatioChange) {
            if (size_ != pixels()) resizeCanvas();
            update();
        }
        return handled;
    }

private:
    void present() {
        const auto size = pixels();
        if (!isExposed() || !size.x || !size.y || runtime_.info().status != Status::Ready) return;
        void* native = metalLayer(reinterpret_cast<void*>(winId()), devicePixelRatio(),
                                  static_cast<int>(size.x), static_cast<int>(size.y));
        if (!surface_ || native != native_) {
            surface_ = std::make_unique<Surface>(runtime_, native);
            native_ = native;
        }
        const Layer* selected = image_ ? image_->getLayer(layer_, index_) : nullptr;
        const auto* src = selected ? selected->getRepresentation<LayerWebGPU>() : nullptr;
        if (!surface_->present(src, size)) requestUpdate();
    }

    size2_t size_{0};
    void* native_ = nullptr;
    std::unique_ptr<Surface> surface_;
};

class CanvasWidget final : public CanvasProcessorWidget, public QWidget, public EventPropagator {
public:
    explicit CanvasWidget(Processor* proc)
        : CanvasProcessorWidget{proc}
        , QWidget{nullptr, ProcessorWidget::isOnTop() ? Qt::Tool : Qt::Window}
        , window_{new CanvasWindow{runtime(*proc)}}
        , name_{proc->onDisplayNameChange([this](std::string_view name, std::string_view) {
            setWindowTitle(utilqt::toQString(name));
        })} {
        setWindowTitle(utilqt::toQString(proc->getDisplayName()));
        setMinimumSize(32, 32);
        setAttribute(Qt::WA_ShowWithoutActivating);
        setAttribute(Qt::WA_MacAlwaysShowToolWindow);
        auto* container = QWidget::createWindowContainer(window_, this);
        container->setFocusPolicy(Qt::StrongFocus);
        container->setMouseTracking(true);
        auto* layout = new QVBoxLayout{this};
        layout->setContentsMargins(0, 0, 0, 0);
        layout->addWidget(container);
        window_->setEventPropagator(this);

        auto* mapper = new InteractionEventMapperQt(
            container, window_,
            [this]() {
                return size2_t{std::max(2, window_->width()), std::max(2, window_->height())};
            },
            [this]() { return window_->imageSize(); },
            [this](dvec2 p) { return window_->depth(p); },
            [this](std::span<ContextMenuEntry>, ContextMenuCategories actions) {
                const auto* proc = dynamic_cast<const CanvasProcessor*>(getProcessor());
                if (proc && !proc->isContextMenuAllowed()) return;
                QMenu menu{this};
                if (actions.contains(ContextMenuCategory::Image)) window_->imageMenu(menu);
                if (!menu.isEmpty()) menu.exec(QCursor::pos());
            },
            [this](Qt::CursorShape shape) { window_->setCursor(shape); });
        window_->installEventFilter(mapper);
        setDimensions(ProcessorWidget::getDimensions());
        setPosition(ProcessorWidget::getPosition());
        utilqt::setFullScreenAndOnTop(this, ProcessorWidget::isFullScreen(),
                                      ProcessorWidget::isOnTop());
        updateVisible(ProcessorWidget::isVisible());
    }

    ~CanvasWidget() override {
        window_->setEventPropagator(nullptr);
        // Release the native surface before QWidget tears down the window container.
        window_->destroy();
    }

    Canvas* getCanvas() const override { return window_; }
    void setVisible(bool visible) override { QWidget::setVisible(visible); }
    void setDimensions(ivec2 dims) override {
        const double ratio = devicePixelRatioF();
        resize(qRound(dims.x / ratio), qRound(dims.y / ratio));
    }
    void setPosition(ivec2 pos) override { move(pos.x, pos.y); }
    void setFullScreen(bool full) override {
        updateFullScreen(full);
        ProcessorWidget::setFullScreen(full);
    }
    void setOnTop(bool top) override {
        updateOnTop(top);
        ProcessorWidget::setOnTop(top);
    }

protected:
    void propagateResizeEvent() override {
        if (window_->isExposed()) {
            window_->resizeCanvas();
        } else {
            ResizeEvent e{size2_t{ProcessorWidget::getDimensions()}};
            getProcessor()->propagateEvent(&e, nullptr);
        }
    }
    void propagateEvent(Event* event, Outport* source) override {
        if (const auto* resize = event->getAs<ResizeEvent>()) {
            ProcessorWidget::setDimensions(ivec2{resize->size()});
        }
        getProcessor()->propagateEvent(event, source);
    }
    void updateVisible(bool visible) override { setVisible(visible); }
    void updateDimensions(ivec2 dims) override { setDimensions(dims); }
    void updatePosition(ivec2 pos) override { setPosition(pos); }
    void updateFullScreen(bool full) override {
        utilqt::setFullScreenAndOnTop(this, full, ProcessorWidget::isOnTop());
    }
    void updateOnTop(bool top) override {
        utilqt::setFullScreenAndOnTop(this, ProcessorWidget::isFullScreen(), top);
    }
    void showEvent(QShowEvent* event) override {
        ProcessorWidget::setVisible(true);
        QWidget::showEvent(event);
    }
    void hideEvent(QHideEvent* event) override {
        ProcessorWidget::setVisible(false);
        QWidget::hideEvent(event);
    }
    void moveEvent(QMoveEvent* event) override {
        ProcessorWidget::setPosition(utilqt::toGLM(event->pos()));
        QWidget::moveEvent(event);
    }

private:
    static Runtime& runtime(Processor& proc) {
        auto* module = dynamic_cast<WebGPUModule*>(
            proc.getInviwoApplication()->getModuleByIdentifier("WebGPU"));
        if (!module) throw Exception("Missing WebGPU module");
        return module->getRuntime();
    }
    CanvasWindow* window_;  // Owned by the Qt window container.
    Processor::NameDispatcherHandle name_;
};

}  // namespace
}  // namespace inviwo::webgpu

namespace inviwo {

WebGPUQtModule::WebGPUQtModule(InviwoApplication* app) : InviwoModule{app, "WebGPUQt"} {
    if (!qApp) throw ModuleInitException("WebGPUQt requires a QApplication");
    registerProcessorWidget<webgpu::CanvasWidget, CanvasProcessorWebGPU>();
}

}  // namespace inviwo
