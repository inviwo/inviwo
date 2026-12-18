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

#include "webeditor.h"

#include <inviwo/core/common/inviwoapplication.h>
#include <inviwo/core/network/networklock.h>
#include <inviwo/core/network/networkutils.h>
#include <inviwo/core/network/processornetwork.h>
#include <inviwo/core/ports/inport.h>
#include <inviwo/core/ports/outport.h>
#include <inviwo/core/processors/processordocs.h>
#include <inviwo/core/processors/processorutils.h>
#include <inviwo/core/properties/property.h>
#include <inviwo/core/util/exception.h>
#include <inviwo/qt/applicationbase/undomanager.h>
#include <inviwo/qt/editor/connectiongraphicsitem.h>
#include <inviwo/qt/editor/editorutils.h>
#include <inviwo/qt/editor/helpwidget.h>
#include <inviwo/qt/editor/networkeditor.h>
#include <inviwo/qt/editor/networkeditorview.h>
#include <inviwo/qt/editor/networksearch.h>
#include <inviwo/qt/editor/processorgraphicsitem.h>
#include <inviwo/qt/editor/processorlistview.h>
#include <inviwo/qt/editor/processorlistwidget.h>
#include <modules/qtwidgets/inviwoqtutils.h>
#include <modules/qtwidgets/propertylistwidget.h>
#include <modules/qtwidgets/textlabeloverlay.h>

#include <QApplication>
#include <QButtonGroup>
#include <QGraphicsSceneDragDropEvent>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QResizeEvent>
#include <QScrollArea>
#include <QShortcut>
#include <QSplitter>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

#include <chrono>
#include <string_view>

namespace inviwo {

namespace {
constexpr int splitWidth = 600;

void embed(QDockWidget* dock) {
    dock->setFeatures(QDockWidget::NoDockWidgetFeatures);
    dock->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    dock->setTitleBarWidget(new QWidget(dock));
    dock->titleBarWidget()->setFixedHeight(0);
}

QString classId(const QModelIndex& index) {
    return utilqt::getData(index, ProcessorListModel::Role::ClassIdentifier).toString();
}

// Qt's WASM platform cannot run QDrag::exec without a nested event loop. Keep the
// pointer grab on the list and send the usual processor MIME data to the scene.
class ProcessorDrag : public QObject {
public:
    ProcessorDrag(ProcessorListWidget& list, NetworkEditorView& view, QWidget* parent)
        : QObject(&list), list_{list}, view_{view}, preview_{parent} {
        preview_.setAttribute(Qt::WA_TransparentForMouseEvents);
        preview_.hide();
        list_.view().setDragEnabled(false);
        list_.view().viewport()->installEventFilter(this);
        list_.view().installEventFilter(this);
    }

private:
    bool eventFilter(QObject* obj, QEvent* e) override {
        if (e->type() == QEvent::KeyPress && static_cast<QKeyEvent*>(e)->key() == Qt::Key_Escape &&
            drag_) {
            finish();
            return true;
        }
        if (obj != list_.view().viewport()) return false;
        if (e->type() == QEvent::MouseButtonPress) {
            finish();
            auto* mouse = static_cast<QMouseEvent*>(e);
            if (mouse->button() == Qt::LeftButton) {
                start_ = mouse->position().toPoint();
                id_ = classId(list_.view().indexAt(start_));
            }
        } else if (e->type() == QEvent::MouseMove && !id_.isEmpty()) {
            auto* mouse = static_cast<QMouseEvent*>(e);
            if (!(mouse->buttons() & Qt::LeftButton)) {
                finish();
                return false;
            }
            if (!drag_) {
                if ((mouse->position().toPoint() - start_).manhattanLength() <
                    QApplication::startDragDistance())
                    return false;
                auto processor = list_.createProcessor(id_);
                if (!processor) {
                    finish();
                    return false;
                }
                drag_ = std::make_unique<ProcessorDragObject>(&list_, std::move(processor));
                preview_.setPixmap(drag_->pixmap());
                preview_.adjustSize();
                preview_.raise();
                preview_.show();
            }
            update(*mouse);
            return true;
        } else if (e->type() == QEvent::MouseButtonRelease) {
            auto* mouse = static_cast<QMouseEvent*>(e);
            if (mouse->button() == Qt::LeftButton) {
                if (drag_) {
                    update(*mouse);
                    if (inside_) {
                        send(QEvent::GraphicsSceneDrop);
                        inside_ = false;
                    }
                }
                finish();
            }
        } else if (e->type() == QEvent::Hide || e->type() == QEvent::UngrabMouse) {
            finish();
        }
        return false;
    }

    void update(const QMouseEvent& mouse) {
        const auto global = mouse.globalPosition().toPoint();
        preview_.move(preview_.parentWidget()->mapFromGlobal(global) - drag_->hotSpot());
        pos_ = view_.viewport()->mapFromGlobal(global);
        modifiers_ = mouse.modifiers();
        const bool inside = view_.isVisible() && view_.viewport()->rect().contains(pos_);
        if (inside != inside_) {
            send(inside ? QEvent::GraphicsSceneDragEnter : QEvent::GraphicsSceneDragLeave);
            inside_ = inside;
        }
        if (inside_) send(QEvent::GraphicsSceneDragMove);
    }

    void send(QEvent::Type type) {
        QGraphicsSceneDragDropEvent event(type);
        event.setWidget(view_.viewport());
        event.setScenePos(view_.mapToScene(pos_));
        event.setScreenPos(view_.viewport()->mapToGlobal(pos_));
        event.setMimeData(drag_->mimeData());
        event.setModifiers(modifiers_);
        event.setPossibleActions(Qt::MoveAction);
        event.setProposedAction(Qt::MoveAction);
        QApplication::sendEvent(view_.scene(), &event);
    }

    void finish() {
        if (inside_) send(QEvent::GraphicsSceneDragLeave);
        inside_ = false;
        preview_.hide();
        drag_.reset();
        id_.clear();
    }

    ProcessorListWidget& list_;
    NetworkEditorView& view_;
    QLabel preview_;
    QString id_;
    QPoint start_;
    QPoint pos_;
    Qt::KeyboardModifiers modifiers_;
    std::unique_ptr<ProcessorDragObject> drag_;
    bool inside_ = false;
};
}  // namespace

WebEditor::WebEditor(InviwoApplication& app) {
    setProperty("bgType", "window");
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    layout->setSizeConstraint(QLayout::SetNoConstraint);
    toolbar_ = new QBoxLayout(QBoxLayout::LeftToRight);
    toolbar_->setContentsMargins(10, 9, 10, 9);
    toolbar_->setSpacing(6);
    layout->addLayout(toolbar_);
    auto* tools = new QHBoxLayout();
    tools->setSpacing(6);
    toolbar_->addLayout(tools, 1);

    auto* splitter = new QSplitter(Qt::Horizontal);
    splitter->setChildrenCollapsible(false);
    layout->addWidget(splitter, 1);
    sidebar_ = new QSplitter(Qt::Vertical, splitter);
    sidebar_->setChildrenCollapsible(false);
    properties_ = new PropertyListWidget(sidebar_, &app);
    embed(properties_);
    properties_->findChild<QScrollArea*>()->setMinimumWidth(280);

    scene_ = new NetworkEditor(app, *properties_);
    view_ = new NetworkEditorView(scene_, splitter);
    scene_->setParent(view_);
    splitter->insertWidget(0, view_);

    browser_ = new QWidget(sidebar_);
    auto* column = new QVBoxLayout(browser_);
    column->setContentsMargins(0, 0, 0, 6);
    column->setSpacing(4);
    help_ = new HelpWidget(sidebar_, app);
    embed(help_);
    processors_ = new ProcessorListWidget(
        browser_, app, help_,
        [&app, docs = std::shared_ptr<help::ProcessorDocs>{}]() mutable {
            if (!docs) docs = std::make_shared<help::ProcessorDocs>(help::generateDocs(app));
            return docs;
        },
        [this](const std::shared_ptr<Processor>& processor) {
            try {
                addProcessor(processor);
            } catch (const std::exception& e) {
                view_->getOverlay().setText(e.what(), std::chrono::milliseconds{4000});
            }
        });
    embed(processors_);
    column->addWidget(processors_, 1);
    auto* addRow = new QHBoxLayout();
    addRow->setContentsMargins(8, 0, 8, 0);
    addHint_ = new QLabel(tr("Drag to the network or double-click"));
    addRow->addWidget(addHint_, 1);
    auto* add = new QPushButton(tr("Add"));
    add->setStyleSheet("min-width: 4em; min-height: 26px;");
    add->setToolTip(tr("Insert after the selected processor or on a selected connection."));
    add->setEnabled(false);
    addRow->addWidget(add);
    column->addLayout(addRow);
    auto* selection = processors_->view().selectionModel();
    connect(selection, &QItemSelectionModel::selectionChanged, this, [add, selection]() {
        add->setEnabled(selection->hasSelection() && !classId(selection->currentIndex()).isEmpty());
    });
    connect(add, &QPushButton::clicked, processors_, &ProcessorListWidget::addSelectedProcessor);
    new ProcessorDrag(*processors_, *view_, this);

    browser_->hide();
    help_->hide();
    sidebar_->setSizes({400, 440, 350});
    splitter->setSizes({440, 395});
    splitter->setStretchFactor(0, 1);
    splitter->setStretchFactor(1, 0);

    undo_ = new UndoManager(app.getWorkspaceManager(), scene_->getNetwork());
    undo_->setParent(this);
    for (auto* action : {undo_->getUndoAction(), undo_->getRedoAction()}) {
        auto* button = new QToolButton();
        button->setDefaultAction(action);
        button->setFixedSize(29, 29);
        tools->addWidget(button);
        addAction(action);
    }

    auto button = [this](const QString& name, const QString& tip) {
        auto* b = new QPushButton(name, this);
        b->setStyleSheet(
            "QPushButton { min-width: 0; min-height: 26px; padding: 0 9px; }"
            "QPushButton:checked { background: #32759e; color: white; }");
        b->setToolTip(tip);
        return b;
    };
    auto* find = button(tr("Find"), tr("Search the network (Ctrl+Shift+F)"));
    tools->addWidget(find);
    find->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_F));
    connect(find, &QPushButton::clicked, this, [this]() {
        if (view_->isHidden()) showPanel(Panel::None);
        auto& search = view_->getNetworkSearch();
        search.show();
        search.setFocus();
    });
    auto* remove = button(tr("Delete"), tr("Delete selection"));
    tools->addWidget(remove);
    remove->setEnabled(false);
    connect(scene_, &QGraphicsScene::selectionChanged, this, [this, remove]() {
        remove->setEnabled(!scene_->selectedItems().empty());
        if (auto* p = selectedProcessor()) {
            // A new network selection supersedes the last preview in the list.
            processors_->view().selectionModel()->clear();
            if (help_->isVisible()) help_->showDocForClassName(p->getClassIdentifier());
        }
    });
    connect(remove, &QPushButton::clicked, scene_,
            [this]() { util::exceptionGuard([this]() { scene_->deleteSelection(); }); });
    auto* fit = button(tr("Fit"), tr("Fit the network in the view"));
    tools->addWidget(fit);
    connect(fit, &QPushButton::clicked, this, [this]() {
        if (view_->isHidden()) showPanel(Panel::None);
        view_->fitNetwork();
    });
    tools->addStretch();
    auto* tabs = new QHBoxLayout();
    tabs->setSpacing(6);
    toolbar_->addLayout(tabs);
    panels_ = new QButtonGroup(this);
    panels_->setExclusive(false);
    auto panel = [&](Panel id, const QString& label, const QString& tip) {
        auto* b = button(label, tip);
        tabs->addWidget(b);
        b->setCheckable(true);
        panels_->addButton(b, static_cast<int>(id));
        connect(b, &QPushButton::clicked, this,
                [this, id](bool open) { showPanel(open ? id : Panel::None); });
    };
    panel(Panel::Processors, tr("Processors"),
          tr("Browse processors (D for compatible processors)"));
    panel(Panel::Properties, tr("Properties"), tr("Edit the selected processors"));
    panel(Panel::Help, tr("Help"), tr("Show processor help (F1)"));
    connect(scene_, &NetworkEditor::processorHelpRequested, this, [this](const QString& id) {
        showPanel(Panel::Help);
        help_->showDocForClassName(utilqt::fromQString(id));
    });
    new QShortcut(Qt::Key_F1, this, [this]() { showPanel(Panel::Help); });
    new QShortcut(
        Qt::Key_D, view_,
        [this]() {
            showPanel(Panel::Processors);
            if (auto* p = selectedProcessor()) {
                processors_->setPredecessorProcessor(p->getIdentifier());
                processors_->focusSearch(false);
            }
        },
        Qt::WidgetShortcut);
    showFullScreen();
}

Processor* WebEditor::selectedProcessor() const {
    const auto selection = scene_->selectedItems();
    if (selection.size() != 1) return nullptr;
    auto* item = qgraphicsitem_cast<ProcessorGraphicsItem*>(selection.front());
    return item ? item->getProcessor() : nullptr;
}

void WebEditor::showPanel(Panel panel) {
    const bool browsing = panel == Panel::Processors;
    const bool visibilityChanged = (panel_ == Panel::None) != (panel == Panel::None);
    const bool fromList = panel_ == Panel::Processors;
    panel_ = panel;
    for (auto* button : panels_->buttons()) {
        button->setChecked(panels_->id(button) == static_cast<int>(panel));
    }
    view_->setVisible(width() >= splitWidth || panel == Panel::None);
    properties_->setVisible(panel == Panel::Properties);
    browser_->setVisible(browsing);
    help_->setVisible(browsing || panel == Panel::Help);
    sidebar_->setVisible(panel != Panel::None);
    if (browsing && !listBuilt_) {
        processors_->buildList();
        listBuilt_ = true;
    }
    if (help_->isVisible() && !fromList) {
        const auto* selection = processors_->view().selectionModel();
        const auto id = classId(selection->currentIndex());
        if (browsing && selection->hasSelection() && !id.isEmpty()) {
            help_->showDocForClassName(utilqt::fromQString(id));
        } else if (auto* p = selectedProcessor()) {
            help_->showDocForClassName(p->getClassIdentifier());
        }
    }
    if (browsing) {
        processors_->focusSearch();
    } else if (view_->isVisible()) {
        view_->setFocus();
    }
    if (visibilityChanged) QTimer::singleShot(0, view_, &NetworkEditorView::fitNetwork);
}

void WebEditor::resizeEvent(QResizeEvent* event) {
    QWidget::resizeEvent(event);
    const bool wide = width() >= splitWidth;
    if (!event->oldSize().isValid() || wide != (event->oldSize().width() >= splitWidth)) {
        toolbar_->setDirection(wide ? QBoxLayout::LeftToRight : QBoxLayout::TopToBottom);
        addHint_->setText(wide ? tr("Drag to the network or double-click")
                               : tr("Select a processor and tap Add"));
        showPanel(wide ? Panel::Properties : Panel::None);
    }
    QTimer::singleShot(0, view_, &NetworkEditorView::fitNetwork);
}

void WebEditor::workspaceLoaded() {
    // Respect a saved selection. Show the default raycaster on the first load.
    if (scene_->selectedItems().empty() && !std::string_view{IVW_WEB_TF_PROPERTY}.empty()) {
        if (auto* property = scene_->getNetwork()->getProperty(IVW_WEB_TF_PROPERTY)) {
            if (auto* item =
                    scene_->getProcessorGraphicsItem(property->getOwner()->getProcessor())) {
                item->setSelected(true);
            }
        }
    }
    // Include the initial selection and canvas setup in the first undo state.
    QTimer::singleShot(0, this, [this]() {
        undo_->clear();
        undo_->pushState();
        view_->fitNetwork();
    });
    view_->setFocus();
}

void WebEditor::filesChanged() {
    // The browser chooser emits no Qt input events for the undo manager.
    QTimer::singleShot(0, undo_, &UndoManager::pushStateIfDirty);
}

void WebEditor::addProcessor(const std::shared_ptr<Processor>& processor) {
    auto* network = scene_->getNetwork();
    const NetworkLock lock{network};
    PortConnection target;
    Processor* source = nullptr;
    const auto selection = scene_->selectedItems();
    if (selection.size() == 1) {
        if (auto* edge = qgraphicsitem_cast<ConnectionGraphicsItem*>(selection.front())) {
            target = edge->getPortConnection();
            if (!util::canSplitConnection(*processor, target)) {
                throw Exception("Choose a processor compatible with the selected connection.");
            }
        } else if (auto* item = qgraphicsitem_cast<ProcessorGraphicsItem*>(selection.front())) {
            source = item->getProcessor();
            // Only choose an outgoing connection when the choice is unambiguous.
            for (const auto& edge : network->getConnections()) {
                if (edge.getOutport()->getProcessor() != source ||
                    !util::canSplitConnection(*processor, edge))
                    continue;
                if (target) {
                    target = {};
                    break;
                }
                target = edge;
            }
        }
    }

    if (target) {
        auto* from = target.getOutport()->getProcessor();
        auto* to = target.getInport()->getProcessor();
        const auto start = util::getPosition(from);
        const auto end = util::getPosition(to);
        constexpr int step = 4 * NetworkEditor::gridSpacing;
        if (!util::addProcessorOnConnection(network, processor, target)) {
            throw Exception("Could not insert this processor.");
        }
        if (end.y > start.y && end.y - start.y < 2 * step) {
            const ivec2 delta{0, 2 * step - (end.y - start.y)};
            for (auto* p : util::getSuccessors(to)) util::offsetPosition(p, delta);
        }
        util::setPosition(processor.get(), (start + util::getPosition(to)) / 2);
    } else if (source) {
        utilqt::addProcessorAndConnect(processor, network, source);
    } else {
        const auto center = view_->mapToScene(view_->viewport()->rect().center()).toPoint();
        const auto offset =
            utilqt::findSpaceForProcessors(center, {processor.get()}, network->getProcessors());
        util::offsetPosition(processor.get(), offset);
        network->addProcessor(processor);
    }

    scene_->clearSelection();
    scene_->getProcessorGraphicsItem(processor.get())->setSelected(true);
    if (width() < splitWidth) showPanel(Panel::None);
    view_->fitNetwork();
    view_->centerOn(scene_->getProcessorsBoundingRect().center());
    view_->setFocus();
}

}  // namespace inviwo
