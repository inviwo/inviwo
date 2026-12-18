/*********************************************************************************
 *
 * Inviwo - Interactive Visualization Workshop
 *
 * Copyright (c) 2012-2026 Inviwo Foundation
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

#include <inviwo/qt/editor/networkeditor.h>

#include <inviwo/core/common/inviwoapplication.h>
#include <inviwo/core/common/moduleaction.h>

#include <inviwo/core/interaction/events/keyboardevent.h>
#include <inviwo/core/io/serialization/deserializer.h>
#include <inviwo/core/io/serialization/serializer.h>
#include <inviwo/core/metadata/processormetadata.h>
#include <inviwo/core/metadata/processorwidgetmetadata.h>
#include <inviwo/core/network/processornetworkevaluator.h>
#include <inviwo/core/network/processornetwork.h>
#include <inviwo/core/network/networkutils.h>
#include <inviwo/core/network/networklock.h>
#include <inviwo/core/network/networkannotations.h>
#include <inviwo/core/processors/compositeprocessorutils.h>
#include <inviwo/core/ports/meshport.h>
#include <inviwo/core/ports/imageport.h>
#include <inviwo/core/ports/inport.h>
#include <inviwo/core/ports/outport.h>
#include <inviwo/core/ports/portinspectormanager.h>
#include <inviwo/core/ports/volumeport.h>
#include <inviwo/core/processors/canvasprocessor.h>
#include <inviwo/core/processors/compositeprocessor.h>
#include <inviwo/core/processors/processorfactory.h>
#include <inviwo/core/processors/processorwidgetfactory.h>
#include <inviwo/core/properties/cameraproperty.h>
#include <inviwo/core/processors/processorutils.h>
#include <inviwo/core/processors/sequenceprocessor.h>
#include <inviwo/core/processors/processordocs.h>
#include <inviwo/core/util/factory.h>
#include <inviwo/core/util/settings/linksettings.h>
#include <inviwo/core/util/settings/systemsettings.h>
#include <inviwo/core/util/stdextensions.h>
#include <inviwo/core/util/filesystem.h>
#include <inviwo/core/util/rendercontext.h>
#include <inviwo/core/util/stringconversion.h>
#include <inviwo/core/util/utilities.h>
#include <inviwo/qt/editor/connectiongraphicsitem.h>
#include <inviwo/qt/editor/editorsettings.h>
#include <inviwo/qt/editor/linkdialog/linkdialog.h>
#include <inviwo/qt/editor/linkgraphicsitem.h>
#include <inviwo/qt/editor/networkannotationgraphicsitem.h>
#include <inviwo/qt/editor/processorgraphicsitem.h>
#include <inviwo/qt/editor/processorlinkgraphicsitem.h>
#include <inviwo/qt/editor/processorlistwidget.h>
#include <inviwo/qt/editor/processorportgraphicsitem.h>
#include <inviwo/qt/editor/processorerroritem.h>
#ifdef Q_OS_WASM
#include <inviwo/qt/editor/networkeditorview.h>
#include <modules/qtwidgets/textlabeloverlay.h>
#else
#include <inviwo/qt/editor/inviwomainwindow.h>
#include <inviwo/qt/editor/helpwidget.h>
#endif
#include <inviwo/qt/editor/processormimedata.h>
#include <inviwo/qt/editor/editorutils.h>
#include <modules/qtwidgets/eventconverterqt.h>
#include <modules/qtwidgets/inviwoqtutils.h>
#include <modules/qtwidgets/propertylistwidget.h>
#include <modules/qtwidgets/networkannotationwidget.h>

#include <inviwo/core/rendering/datavisualizermanager.h>

#include <inviwo/qt/editor/processordraghelper.h>
#include <inviwo/qt/editor/connectiondraghelper.h>
#include <inviwo/qt/editor/linkdraghelper.h>
#include <inviwo/qt/editor/subpropertyselectiondialog.h>
#include <inviwo/qt/editor/sourcetools.h>

#include <QApplication>
#include <QClipboard>
#include <QGraphicsItem>
#include <QGraphicsSceneMouseEvent>
#include <QMenu>
#include <QVarLengthArray>
#include <QTimer>
#include <QPainter>
#include <QMimeData>
#include <QMargins>
#include <QGraphicsView>
#include <QGraphicsSimpleTextItem>
#include <QInputDialog>

#include <fmt/std.h>

#include <functional>
#include <map>
#include <vector>

namespace inviwo {

#ifdef Q_OS_WASM
NetworkEditor::NetworkEditor(InviwoApplication& app, PropertyListWidget& properties)
#else
NetworkEditor::NetworkEditor(InviwoMainWindow* mainWindow)
#endif
    : QGraphicsScene()
    , processorDragHelper_{new ProcessorDragHelper(*this)}
    , linkDragHelper_{new LinkDragHelper(*this)}
    , connectionOutDragHelper_{new ConnectionOutDragHelper(*this)}
    , connectionInDragHelper_{new ConnectionInDragHelper(*this)}
    , processorItem_{nullptr}
    , automation_{*this}
    , annotations_{this}
#ifdef Q_OS_WASM
    , properties_(&properties)
    , network_(app.getProcessorNetwork())
#else
    , mainWindow_(mainWindow)
    , network_(mainWindow->getInviwoApplication()->getProcessorNetwork())
#endif
    , backgroundVisible_(true)
    , adjustSceneToChange_(true) {

    // The bsp crashes sometimes, maybe a fixed size will help,
    // setBspTreeDepth(5);
    // Otherwise disabling might be better
    setItemIndexMethod(QGraphicsScene::NoIndex);

    setObjectName(name);

    network_->getApplication()->getProcessorNetworkEvaluator()->setExceptionHandler(
        [this](Processor* processor, EvaluationType type, SourceContext) {
            const auto& id = processor->getIdentifier();
            const auto error = [&](std::string_view error) {
                if (auto* pgi = getProcessorGraphicsItem(processor)) {
                    pgi->processorException(error);
                }
            };

            try {
                throw;
            } catch (const Exception& e) {
                error(fmt::format("{}: {}", type, e.getMessage()));
                log::exception(e, "{} Error in {} : {}", id, type, e.getFullMessage());
            } catch (const fmt::format_error& e) {
                error(fmt::format("{}: {}", type, e.what()));
                log::error("{} Error in {} using fmt formatting: {}\n{}", id, type, e.what(),
                           util::fmtHelp.view());
            } catch (const std::exception& e) {
                error(fmt::format("{}: {}", type, e.what()));
                log::error("{} Error in {} : {}", id, type, e.what());
            } catch (...) {
                error(fmt::format("{}: Unknown error", type));
                log::error("{} Error in {} : Unknown error", id, type);
            }
        });

    network_->addObserver(this);
    network_->getApplication()->getNetworkAnnotations().addObserver(&annotations_);

    installEventFilter(processorDragHelper_);

    setSceneRect(QRectF());

    // If selection contains processors don't select any other items
    connect(this, &QGraphicsScene::selectionChanged, this, [this]() {
        auto selection = selectedItems();
        if (util::contains_if(selection, [](auto i) {
                return qgraphicsitem_cast<ProcessorGraphicsItem*>(i) != nullptr;
            })) {
            for (auto* i : selection) {
                if (qgraphicsitem_cast<ProcessorGraphicsItem*>(i) == nullptr) {
                    i->setSelected(false);
                }
            }
        }
    });

#if IVW_PROFILING && !defined(Q_OS_WASM)
    auto& showCounts = mainWindow_->getEditorSettings()->showProcessorEvaluationCounts;
    ProcessorGraphicsItem::setShowCount(showCounts.get());
    onShowCounts_ = showCounts.onChangeScoped(
        [&showCounts]() { ProcessorGraphicsItem::setShowCount(showCounts.get()); });
#endif
}

ProcessorNetwork* NetworkEditor::getNetwork() const { return network_; }
#ifdef Q_OS_WASM
PropertyListWidget* NetworkEditor::propertyList() const { return properties_; }
TextLabelOverlay& NetworkEditor::getOverlay() const {
    return static_cast<NetworkEditorView*>(views().front())->getOverlay();
}
#else
PropertyListWidget* NetworkEditor::propertyList() const { return mainWindow_->getPropertyListWidget(); }
InviwoMainWindow* NetworkEditor::getMainWindow() const { return mainWindow_; }
TextLabelOverlay& NetworkEditor::getOverlay() const {
    return mainWindow_->getNetworkEditorOverlay();
}
#endif

ProcessorGraphicsItem* NetworkEditor::addProcessorRepresentations(Processor* processor) {
    // generate GUI representations (graphics item, property widget, processor widget)
    ProcessorGraphicsItem* ret = addProcessorGraphicsItem(processor);

    if (auto* processorWidget = processor->getProcessorWidget()) {
        if (auto* md = processor->getMetaData<BoolMetaData>("PortInspector"); md && md->get()) {
            if (auto* widget = dynamic_cast<QWidget*>(processorWidget)) {
                const auto size = processorWidget->getDimensions();
                widget->setMinimumSize(size.x, size.y);
                widget->setMaximumSize(size.x, size.y);
                widget->setWindowFlags(Qt::CustomizeWindowHint | Qt::Tool);
            }
            processorWidget->setVisible(true);
        }
    }

    return ret;
}

void NetworkEditor::removeProcessorRepresentations(Processor* processor) {
    removeProcessorGraphicsItem(processor);
    removeAndDeletePropertyWidgets(processor);
}

ProcessorGraphicsItem* NetworkEditor::addProcessorGraphicsItem(Processor* processor) {
    // generate GUI representation and add to editor
    auto* processorGraphicsItem = new ProcessorGraphicsItem(processor);
    processorGraphicsItems_[processor] = processorGraphicsItem;
    addItem(processorGraphicsItem);
    updateSceneSize();
    if (adjustSceneToChange_ && processorGraphicsItem->isVisible()) {
        for (auto* v : views()) {
            v->ensureVisible(processorGraphicsItem);
        }
    }
    return processorGraphicsItem;
}

void NetworkEditor::removeProcessorGraphicsItem(Processor* processor) {
    // obtain processor graphics item through processor
    auto* processorGraphicsItem = getProcessorGraphicsItem(processor);
    if (processorItem_ == processorGraphicsItem) {
        processorItem_ = nullptr;
    }
    automation_.clear(processorGraphicsItem);
    processorDragHelper_->clear(processorGraphicsItem);

    removeItem(processorGraphicsItem);
    processorGraphicsItems_.erase(processor);
    // delete processor graphics item
    delete processorGraphicsItem;

    updateSceneSize();
}

void NetworkEditor::addPropertyWidgets(Processor* processor) {
    const auto it = std::ranges::find_if(processorGraphicsItems_, [&](const auto& item) {
        return item.first != processor && item.second->isSelected();
    });
    if (it == processorGraphicsItems_.end() ||
        QApplication::keyboardModifiers().testFlag(Qt::ControlModifier)) {
        QCoreApplication::postEvent(
            propertyList(),
            new PropertyListEvent(PropertyListEvent::Action::Add, processor->getIdentifier()),
            Qt::LowEventPriority);
    }
}

void NetworkEditor::removePropertyWidgets(Processor* processor) {
    QCoreApplication::postEvent(
        propertyList(),
        new PropertyListEvent(PropertyListEvent::Action::Remove, processor->getIdentifier()),
        Qt::LowEventPriority);
}

void NetworkEditor::removeAndDeletePropertyWidgets(Processor* processor) {
    // Will not use events here since we might delete the processor
    propertyList()->removeAndDeleteProcessorProperties(processor);
}

ConnectionGraphicsItem* NetworkEditor::addConnectionGraphicsItem(const PortConnection& connection) {
    Outport* outport = connection.getOutport();
    Inport* inport = connection.getInport();

    const auto* outProcessor = getProcessorGraphicsItem(outport->getProcessor());
    const auto* inProcessor = getProcessorGraphicsItem(inport->getProcessor());

    auto* connectionGraphicsItem =
        new ConnectionGraphicsItem(outProcessor->getOutportGraphicsItem(outport),
                                   inProcessor->getInportGraphicsItem(inport), connection);

    connectionGraphicsItems_[connection] = connectionGraphicsItem;
    addItem(connectionGraphicsItem);
    connectionGraphicsItem->setVisible(outProcessor->isVisible() && inProcessor->isVisible());

    return connectionGraphicsItem;
}

void NetworkEditor::removeConnection(ConnectionGraphicsItem* connectionGraphicsItem) {
    Outport* outport = connectionGraphicsItem->getOutport();
    Inport* inport = connectionGraphicsItem->getInport();

    automation_.clear(connectionGraphicsItem);
    processorDragHelper_->clear(connectionGraphicsItem);

    rendercontext::activateDefault();
    network_->removeConnection(outport, inport);
}

void NetworkEditor::removeConnectionGraphicsItem(const PortConnection& connection) {
    ConnectionGraphicsItem* connectionGraphicsItem = connectionGraphicsItems_[connection];
    processorDragHelper_->clear(connectionGraphicsItem);
    connectionGraphicsItems_.erase(connection);
    delete connectionGraphicsItem;
}

LinkConnectionGraphicsItem* NetworkEditor::addLinkGraphicsItem(Processor* processor1,
                                                               Processor* processor2) {
    if (processor1 && processor2) {
        auto* p1 = getProcessorGraphicsItem(processor1)->getLinkGraphicsItem();
        auto* p2 = getProcessorGraphicsItem(processor2)->getLinkGraphicsItem();

        auto* linkGraphicsItem = new LinkConnectionGraphicsItem(p1, p2);
        linkGraphicsItems_[ProcessorPair(processor1, processor2)] = linkGraphicsItem;
        addItem(linkGraphicsItem);
        return linkGraphicsItem;
    }
    return nullptr;
}

void NetworkEditor::removeLink(LinkConnectionGraphicsItem* linkGraphicsItem) {
    const auto links = network_->getLinksBetweenProcessors(
        linkGraphicsItem->getSrcProcessorGraphicsItem()->getProcessor(),
        linkGraphicsItem->getDestProcessorGraphicsItem()->getProcessor());

    rendercontext::activateDefault();
    const NetworkLock lock(network_);
    for (const auto& link : links) {
        network_->removeLink(link.getSource(), link.getDestination());
    }
}

void NetworkEditor::removeLinkGraphicsItem(LinkConnectionGraphicsItem* linkGraphicsItem) {
    if (linkGraphicsItem) {
        linkGraphicsItems_.erase(
            ProcessorPair(linkGraphicsItem->getDestProcessorGraphicsItem()->getProcessor(),
                          linkGraphicsItem->getSrcProcessorGraphicsItem()->getProcessor()));
        delete linkGraphicsItem;
    }
}

void NetworkEditor::showLinkDialog(Processor* processor1, Processor* processor2) {
#ifdef Q_OS_WASM
    auto* dialog = new LinkDialog(processor1, processor2, views().front());
#else
    auto* dialog = new LinkDialog(processor1, processor2, mainWindow_);
#endif
    dialog->show();
}

std::shared_ptr<const Image> NetworkEditor::renderPortInspectorImage(Outport* outport) {
#ifdef Q_OS_WASM
    // The browser has one surface and cannot synchronously read a WebGPU image.
    return {};
#else
    auto* pim = mainWindow_->getInviwoApplication()->getPortInspectorManager();
    return pim->renderPortInspectorImage(outport);
#endif
}

ProcessorGraphicsItem* NetworkEditor::getProcessorGraphicsItem(Processor* key) const {
    return util::map_find_or_null(processorGraphicsItems_, key);
}

ConnectionGraphicsItem* NetworkEditor::getConnectionGraphicsItem(const PortConnection& key) const {
    return util::map_find_or_null(connectionGraphicsItems_, key);
}

LinkConnectionGraphicsItem* NetworkEditor::getLinkGraphicsItem(const ProcessorPair& key) const {
    return util::map_find_or_null(linkGraphicsItems_, key);
}

LinkConnectionGraphicsItem* NetworkEditor::getLinkGraphicsItem(Processor* processor1,
                                                               Processor* processor2) const {
    return getLinkGraphicsItem(ProcessorPair(processor1, processor2));
}

void NetworkEditor::setBackgroundVisible(bool visible) {
    if (visible == backgroundVisible_) {
        return;
    }
    backgroundVisible_ = visible;
    invalidate(QRectF(), SceneLayer::BackgroundLayer);
}

bool NetworkEditor::isBackgroundVisible() const { return backgroundVisible_; }

void NetworkEditor::updateSceneSize() {
    if (adjustSceneToChange_ && !processorItem_) {
        setSceneRect(getProcessorsBoundingRect());
        notifyObserversSceneSizeChanged();
    }
}

QRectF NetworkEditor::getProcessorsBoundingRect() const {
    QRectF rect;
    for (const auto& item : processorGraphicsItems_) {
        if (item.second->isVisible()) {
            rect = rect.united(item.second->sceneBoundingRect());
        }
    }
    return rect;
}

std::string_view NetworkEditor::getMimeTag() { return "application/x.vnd.inviwo.network+xml"; }

ProcessorGraphicsItem* NetworkEditor::getProcessorGraphicsItemAt(QPointF pos) const {
    return getGraphicsItemAt<ProcessorGraphicsItem>(pos);
}
ProcessorInportGraphicsItem* NetworkEditor::getProcessorInportGraphicsItemAt(QPointF pos) const {
    return getGraphicsItemAt<ProcessorInportGraphicsItem>(pos);
}

ProcessorOutportGraphicsItem* NetworkEditor::getProcessorOutportGraphicsItemAt(QPointF pos) const {
    return getGraphicsItemAt<ProcessorOutportGraphicsItem>(pos);
}

ConnectionGraphicsItem* NetworkEditor::getConnectionGraphicsItemAt(QPointF pos) const {
    return getGraphicsItemAt<ConnectionGraphicsItem>(pos);
}
LinkConnectionGraphicsItem* NetworkEditor::getLinkGraphicsItemAt(QPointF pos) const {
    return getGraphicsItemAt<LinkConnectionGraphicsItem>(pos);
}

NetworkAnnotationGraphicsItem* NetworkEditor::getNetworkAnnotationGraphicsItemAt(
    QPointF pos) const {
    return getGraphicsItemAt<NetworkAnnotationGraphicsItem>(pos);
}

NetworkAnnotationsQt& NetworkEditor::getAnnotationManager() { return annotations_; }

const NetworkAnnotationsQt& NetworkEditor::getAnnotationManager() const { return annotations_; }

void NetworkEditor::mousePressEvent(QGraphicsSceneMouseEvent* e) {
    util::exceptionGuard([&]() {
        if (auto* p = getProcessorGraphicsItemAt(e->scenePos())) {
            processorItem_ = p;
            automation_.enter(processorItem_->pos(), e->modifiers(),
                              *processorItem_->getProcessor());
        }
    });
    QGraphicsScene::mousePressEvent(e);
}

void NetworkEditor::mouseMoveEvent(QGraphicsSceneMouseEvent* e) {
    util::exceptionGuard([&]() {
        if (processorItem_) {
            automation_.move(processorItem_->pos(), e->modifiers(),
                             *processorItem_->getProcessor());
        }
    });
    QGraphicsScene::mouseMoveEvent(e);
}

void NetworkEditor::mouseReleaseEvent(QGraphicsSceneMouseEvent* e) {
    util::exceptionGuard([&]() {
        for (const auto& elem : processorGraphicsItems_) {
            const QPointF pos = elem.second->pos();
            const QPointF newPos = snapToGrid(pos);
            if (pos != newPos) elem.second->setPos(newPos);
        }

        if (processorItem_) {
            automation_.drop(processorItem_->pos(), e->modifiers(),
                             *processorItem_->getProcessor());
            processorItem_ = nullptr;
            updateSceneSize();
        } else {
            automation_.leave();
        }

        const auto modifiers = QApplication::keyboardModifiers();
        if (modifiers.testFlag(Qt::ShiftModifier) || modifiers.testFlag(Qt::AltModifier)) {
            for (auto* item : selectedItems()) {
                if (const auto* gp = qgraphicsitem_cast<ProcessorGraphicsItem*>(item)) {
                    if (modifiers.testFlag(Qt::ShiftModifier)) {
                        for (auto* proc : util::getDirectSuccessors(gp->getProcessor())) {
                            if (const auto it = processorGraphicsItems_.find(proc);
                                it != processorGraphicsItems_.end()) {
                                it->second->setSelected(true);
                            }
                        }
                    }
                    if (modifiers.testFlag(Qt::AltModifier)) {
                        for (auto* proc : util::getDirectPredecessors(gp->getProcessor())) {
                            if (const auto it = processorGraphicsItems_.find(proc);
                                it != processorGraphicsItems_.end()) {
                                it->second->setSelected(true);
                            }
                        }
                    }
                }
            }
        }
    });

    QGraphicsScene::mouseReleaseEvent(e);
}

void NetworkEditor::mouseDoubleClickEvent(QGraphicsSceneMouseEvent* e) {
    util::exceptionGuard([&]() {
        if (const auto* p = getProcessorGraphicsItemAt(e->scenePos())) {
            if (const auto* processor = p->getProcessor()) {
                if (auto* widget = processor->getProcessorWidget()) {
                    widget->setVisible(!widget->isVisible());
                }
            }
            e->accept();
        } else if (auto* linkGraphicsItem = getLinkGraphicsItemAt(e->scenePos())) {
            showLinkDialog(linkGraphicsItem->getSrcProcessorGraphicsItem()->getProcessor(),
                           linkGraphicsItem->getDestProcessorGraphicsItem()->getProcessor());
            e->accept();
        } else {
            QGraphicsScene::mouseDoubleClickEvent(e);
        }
    });
}

void NetworkEditor::keyPressEvent(QKeyEvent* keyEvent) {
    QGraphicsScene::keyPressEvent(keyEvent);

    util::exceptionGuard([&]() {
        if (processorItem_) {
            automation_.move(processorItem_->pos(), keyEvent->modifiers(),
                             *processorItem_->getProcessor());
        }

#ifdef Q_OS_WASM
        if (!keyEvent->isAccepted() && !processorItem_) {
            if (keyEvent->key() == Qt::Key_Delete || keyEvent->key() == Qt::Key_Backspace) {
                deleteSelection();
                keyEvent->accept();
            } else if (keyEvent->matches(QKeySequence::SelectAll)) {
                selectAll();
                keyEvent->accept();
            }
        }
#else
        if (keyEvent->key() == Qt::Key_D) {
            keyEvent->accept();
#include <warn/push>
#include <warn/ignore/deprecated-declarations>
            // suppress MSVC implicit conversion warning between a QList::iterator and a raw pointer
            const auto selected = selectedItems() | std::views::transform([](auto* p) {
                                      return qgraphicsitem_cast<ProcessorGraphicsItem*>(p);
                                  }) |
                                  std::views::filter([](auto* p) { return p != nullptr; }) |
                                  std::views::take(1) |
                                  std::views::transform([](auto* p) { return p->getProcessor(); }) |
                                  std::ranges::to<std::vector>();
#include <warn/pop>

            if (!selected.empty()) {
                mainWindow_->getProcessorTreeWidget()->setPredecessorProcessor(
                    selected.front()->getIdentifier());
                mainWindow_->getProcessorTreeWidget()->focusSearch(false);
            }
        }
#endif

        if (!keyEvent->isAccepted()) {
            KeyboardEvent pressKeyEvent(
                utilqt::getKeyButton(keyEvent), KeyState::Press, utilqt::getModifiers(keyEvent),
                keyEvent->nativeVirtualKey(), utilqt::fromQString(keyEvent->text()));
            propagateEventToSelectedProcessorsAndSettings(pressKeyEvent);
        }
    });
}

void NetworkEditor::keyReleaseEvent(QKeyEvent* keyEvent) {
    QGraphicsScene::keyPressEvent(keyEvent);

    util::exceptionGuard([&]() {
        if (processorItem_) {
            automation_.move(processorItem_->pos(), keyEvent->modifiers(),
                             *processorItem_->getProcessor());
        }

        if (!keyEvent->isAccepted()) {
            KeyboardEvent releaseKeyEvent(
                utilqt::getKeyButton(keyEvent), KeyState::Release, utilqt::getModifiers(keyEvent),
                keyEvent->nativeVirtualKey(), utilqt::fromQString(keyEvent->text()));
            propagateEventToSelectedProcessorsAndSettings(releaseKeyEvent);
        }
    });
}

void NetworkEditor::deleteAndKeepConnections(ProcessorGraphicsItem* processor) {
    rendercontext::activateDefault();

    auto* p = processor->getProcessor();
    for (auto& prop : p->getPropertiesRecursive()) {
        const auto links = network_->getPropertiesLinkedTo(prop);
        auto bidirectional = util::copy_if(
            links, [&](Property* dst) { return network_->isLinkedBidirectional(prop, dst); });
        if (bidirectional.size() > 1) {
            for (size_t i = 1; i < bidirectional.size(); ++i) {
                network_->addLink(bidirectional[0], bidirectional[i]);
                network_->addLink(bidirectional[i], bidirectional[0]);
            }
        }
    }

    const auto& inports = p->getInports();
    const auto& outports = p->getOutports();
    for (size_t i = 0; i < std::min(inports.size(), outports.size()); ++i) {
        if (inports[i]->isConnected() && outports[i]->isConnected()) {
            auto* out = inports[i]->getConnectedOutport();
            const auto ins = outports[i]->getConnectedInports();
            network_->removeConnection(out, inports[i]);
            for (auto* in : ins) {
                network_->removeConnection(outports[i], in);
                network_->addConnection(out, in);
            }
        }
    }
    network_->removeProcessor(p);
}

#ifdef Q_OS_WASM
void NetworkEditor::contextMenuEvent(QGraphicsSceneContextMenuEvent* e) {
    // Resolve the selection when the action runs. A workspace can be replaced
    // while a browser popup is open.
    for (auto* item : items(e->scenePos())) {
        if (item->flags().testFlag(QGraphicsItem::ItemIsSelectable)) {
            if (!item->isSelected()) {
                clearSelection();
                item->setSelected(true);
            }
            break;
        }
    }
    auto menu = std::make_unique<QMenu>();
    const auto selected = selectedItems();
    if (selected.size() == 1 && qgraphicsitem_cast<ProcessorGraphicsItem*>(selected.front())) {
        menu->addAction(tr("Duplicate"), this, util::exceptionGuarded([this]() {
                            if (!selectedItems().empty()) paste(*copy());
                        }));
        menu->addAction(tr("Delete and Keep Connections"), this, util::exceptionGuarded([this]() {
                            const auto items = selectedItems();
                            if (items.size() != 1) return;
                            if (auto* p = qgraphicsitem_cast<ProcessorGraphicsItem*>(items.front())) {
                                const NetworkLock lock{network_};
                                deleteAndKeepConnections(p);
                            }
                        }));
        menu->addAction(tr("Show Help"), this, [this]() {
            const auto items = selectedItems();
            if (items.size() != 1) return;
            if (auto* p = qgraphicsitem_cast<ProcessorGraphicsItem*>(items.front())) {
                showProcessorHelp(p->getProcessor()->getClassIdentifier(), true);
            }
        });
    }
    menu->addAction(tr("Delete"), this, util::exceptionGuarded([this]() { deleteSelection(); }))
        ->setEnabled(!selected.empty());
    menu->addSeparator();
    menu->addAction(tr("Select All"), this, &NetworkEditor::selectAll);
    menu->addAction(tr("Fit Network"), static_cast<NetworkEditorView*>(views().front()),
                    &NetworkEditorView::fitNetwork);
    utilqt::showContextMenu(std::move(menu), e->widget(), e->screenPos());
    e->accept();
}

void NetworkEditor::showProcessorHelp(const std::string& classIdentifier, bool) {
    emit processorHelpRequested(utilqt::toQString(classIdentifier));
}
#else
void NetworkEditor::addVisualizers(QMenu& menu, ProcessorOutportGraphicsItem* ogi) {
    auto* outport = ogi->getPort();

    auto* app = mainWindow_->getInviwoApplication();
    auto* pim = app->getPortInspectorManager();

    if (pim->isPortInspectorSupported(outport)) {
        const auto pos = ogi->mapPosToSceen(ogi->rect().center());
        const bool hasInspector = pim->hasPortInspector(outport);
        auto* showPortInsector =
            menu.addAction(tr(hasInspector ? "Hide Port Inspector" : "Show Port &Inspector"));
        showPortInsector->setCheckable(true);
        showPortInsector->setChecked(hasInspector);
        connect(showPortInsector, &QAction::triggered,
                util::exceptionGuarded([pim, outport, pos]() {
                    if (!pim->hasPortInspector(outport)) {
                        pim->addPortInspector(outport, ivec2(pos.x(), pos.y()));
                    } else {
                        pim->removePortInspector(outport);
                    }
                }));
    }

    const auto dataVis = app->getDataVisualizerManager()->getDataVisualizersForOutport(outport);
    if (!dataVis.empty()) {
        auto* subMenu = menu.addMenu("Add Visualizer");
        for (auto* vis : dataVis) {
            const auto* action = subMenu->addAction(utilqt::toQString(vis->getName()));
            connect(action, &QAction::triggered, util::exceptionGuarded([this, vis, outport]() {
                        addVisualizer(vis, outport);
                    }));
        }
    }

    {
        auto* subMenu = menu.addMenu("Add Processor");
        const auto docs = mainWindow_->getDocs();

        const auto outDataCId = outport->getDataInfo().cid;
        auto items =
            docs->map | std::views::values |
            std::views::filter([&](const help::HelpProcessor& doc) {
                return std::ranges::any_of(doc.inports, [&](const help::HelpInport& inport) {
                    return inport.data.cid == outDataCId;
                });
            }) |
            std::views::transform([&](const help::HelpProcessor& doc) {
                return std::tuple{doc.classIdentifier, doc.displayName};
            }) |
            std::ranges::to<std::vector>();

        std::ranges::sort(items, std::ranges::less{},
                          [](const auto& item) -> decltype(auto) { return std::get<1>(item); });

        for (const auto& [classIdentifier, displayName] : items) {
            const auto* action = subMenu->addAction(utilqt::toQString(displayName));
            connect(action, &QAction::triggered, this,
                    util::exceptionGuarded([app, outport, pcid = classIdentifier]() {
                        rendercontext::activateDefault();
                        if (const auto p = app->getProcessorFactory()->createShared(pcid)) {
                            utilqt::addProcessorAndConnect(p, app->getProcessorNetwork(), outport);
                        }
                    }));
        }
    }

    if (const auto* imagePort = dynamic_cast<ImageOutport*>(outport)) {
        if (const auto image = imagePort->getData()) {
            menu.addSeparator();
            utilqt::addImageActions(menu, *image);
        }
    }
}

void NetworkEditor::addVisualizer(DataVisualizer* vis, Outport* outport) {
    const AdjustSceneToChangesBlocker blocker(*this);
    rendercontext::activateDefault();

    const auto srcPos = utilqt::toQPoint(util::getPosition(outport->getProcessor()));
    const auto current = network_->getProcessors();
    const auto added = vis->addVisualizerNetwork(outport, network_);

    // We will place the DataVisualizer network, below the outport.
    const auto offset = utilqt::findSpaceForProcessors(srcPos, added, current);
    util::offsetPosition(added, offset);
}

void NetworkEditor::editLabel(std::string_view type, const std::function<std::string_view()>& get,
                              const std::function<void(std::string_view)>& set) {

    bool ok{false};
    const auto text = QInputDialog::getText(nullptr, "Rename", utilqt::toQString(type),
                                            QLineEdit::Normal, utilqt::toQString(get()), &ok,
                                            Qt::WindowFlags() | Qt::MSWindowsFixedSizeDialogHint);
    if (ok && !text.isEmpty()) {
        util::exceptionGuard([&] { set(utilqt::fromQString(text)); });
    }
}

// NOLINTNEXTLINE(readability-function-cognitive-complexity)
void NetworkEditor::addProcessorMenuItems(QMenu& menu, ProcessorGraphicsItem* processor) {
    if (auto* widget = processor->getProcessor()->getProcessorWidget()) {
        QAction* showAction = menu.addAction(tr("&Show Widget"));
        showAction->setCheckable(true);
        showAction->setChecked(widget->isVisible());
        connect(showAction, &QAction::triggered,
                util::exceptionGuarded([widget]() { widget->setVisible(!widget->isVisible()); }));
    } else if (auto* comp = dynamic_cast<CompositeProcessor*>(processor->getProcessor());
               comp && util::any_of(comp->getSubNetwork().processorRange(),
                                    [](const Processor& p) { return p.hasProcessorWidget(); })) {
        QMenu* subMenu = menu.addMenu("Widgets");
        for (const auto& subProcessor : comp->getSubNetwork().processorRange()) {
            if (auto* subWidget = subProcessor.getProcessorWidget()) {
                QAction* showAction = subMenu->addAction(utilqt::toQString(
                    fmt::format("Show {} Widget", subProcessor.getDisplayName())));
                showAction->setCheckable(true);
                showAction->setChecked(subWidget->isVisible());
                connect(showAction, &QAction::triggered, util::exceptionGuarded([subWidget]() {
                            subWidget->setVisible(!subWidget->isVisible());
                        }));
            }
        }
    }

    const auto* editName = menu.addAction(tr("Edit Name"));
    connect(editName, &QAction::triggered, [this, processor]() {
        clearSelection();
        processor->setSelected(true);
        editLabel(
            "Name:", [processor]() { return processor->getProcessor()->getDisplayName(); },
            [processor](std::string_view displayName) {
                processor->getProcessor()->setDisplayName(displayName);
            });
    });

    const auto* editIdentifier = menu.addAction(tr("Edit Identifier"));
    connect(editIdentifier, &QAction::triggered, [this, processor]() {
        clearSelection();
        processor->setSelected(true);
        editLabel(
            "Identifier:", [processor]() { return processor->getProcessor()->getIdentifier(); },
            [processor](std::string_view identifier) {
                processor->getProcessor()->setIdentifier(identifier);
            });
    });

#if IVW_PROFILING
    const auto* resetTimeMeasurementsAction =
        menu.addAction(QIcon(":svgicons/timer.svg"), tr("Reset &Time Measurements"));
    connect(resetTimeMeasurementsAction, &QAction::triggered,
            util::exceptionGuarded([processor]() { processor->resetTimeMeasurements(); }));
#endif

    const auto* delprocessor =
        menu.addAction(QIcon(":/svgicons/edit-delete.svg"), tr("Delete && &Keep Connections"));
    connect(delprocessor, &QAction::triggered,
            util::exceptionGuarded([this, processor]() { deleteAndKeepConnections(processor); }));

    menu.addSeparator();
    const auto* invalidateOutputAction = menu.addAction(tr("Invalidate &Output"));
    connect(invalidateOutputAction, &QAction::triggered, util::exceptionGuarded([processor]() {
                processor->getProcessor()->invalidate(InvalidationLevel::InvalidOutput);
            }));

    const auto* invalidateResourcesAction = menu.addAction(tr("Invalidate &Resources"));
    connect(invalidateResourcesAction, &QAction::triggered, util::exceptionGuarded([processor]() {
                processor->getProcessor()->invalidate(InvalidationLevel::InvalidResources);
            }));

    menu.addSeparator();

    const auto* showPropAction = menu.addAction(tr("Show &Properties"));
    connect(showPropAction, &QAction::triggered, util::exceptionGuarded([this, processor]() {
                auto plw = std::make_unique<PropertyListWidget>(
                    mainWindow_, mainWindow_->getInviwoApplication());
                plw->setFloating(true);
                plw->addProcessorProperties(processor->getProcessor());
                plw->setWindowTitle(utilqt::toQString(processor->getProcessor()->getDisplayName()));
                plw->show();
                processor->adoptWidget(std::move(plw));
            }));

    const auto* internalLink = menu.addAction(tr("Show Internal &Links"));
    connect(internalLink, &QAction::triggered,
            util::exceptionGuarded([this, processor = processor->getProcessor()]() {
                auto* dialog = new LinkDialog(processor, processor, mainWindow_);
                dialog->show();
            }));

    menu.addSeparator();

    const auto* selectPre = menu.addAction(tr("Select Predecessors"));
    connect(selectPre, &QAction::triggered,
            util::exceptionGuarded([this, processor = processor->getProcessor()]() {
                for (auto* p : util::getPredecessors(processor)) {
                    if (const auto it = processorGraphicsItems_.find(p);
                        it != processorGraphicsItems_.end()) {
                        it->second->setSelected(true);
                    }
                }
            }));
    const auto* selectSuc = menu.addAction(tr("Select Successors"));
    connect(selectSuc, &QAction::triggered,
            util::exceptionGuarded([this, processor = processor->getProcessor()]() {
                for (auto* p : util::getSuccessors(processor)) {
                    if (const auto it = processorGraphicsItems_.find(p);
                        it != processorGraphicsItems_.end()) {
                        it->second->setSelected(true);
                    }
                }
            }));

    menu.addSeparator();

    const QAction* helpAction = menu.addAction(QIcon(":/svgicons/help.svg"), tr("Show &Help"));
    connect(helpAction, &QAction::triggered, util::exceptionGuarded([this, processor]() {
                showProcessorHelp(processor->getProcessor()->getClassIdentifier(), true);
            }));

    const std::filesystem::path processorFile{processor->getProcessor()->getProcessorInfo().file};
    const QAction* openSource = menu.addAction(QIcon(":/svgicons/open.svg"), "Open Source");
    connect(openSource, &QAction::triggered, this, util::exceptionGuarded([this, processorFile]() {
                util::openProcessorFile(
                    {.cppFile = processorFile,
                     .header = false,
                     .web = QApplication::keyboardModifiers().testFlag(Qt::ControlModifier),
                     .manager = &mainWindow_->getInviwoApplication()->getModuleManager()});
            }));
    const QAction* openHeader = menu.addAction(QIcon(":/svgicons/open.svg"), "Open Header");
    connect(openHeader, &QAction::triggered, this, util::exceptionGuarded([this, processorFile]() {
                util::openProcessorFile(
                    {.cppFile = processorFile,
                     .header = true,
                     .web = QApplication::keyboardModifiers().testFlag(Qt::ControlModifier),
                     .manager = &mainWindow_->getInviwoApplication()->getModuleManager()});
            }));

    using ActionAndState =
        std::pair<std::reference_wrapper<const ModuleAction>, ModuleAction::State>;
    std::map<std::string, std::vector<ActionAndState>> groupedActions;
    for (const auto& action : mainWindow_->getInviwoApplication()->getModuleActions()) {
        if (action.type() == ModuleAction::Type::Processor && !action.expired()) {
            const auto state = action.state(*processor->getProcessor());
            if (state != ModuleAction::State::Unavailable) {
                groupedActions[action.group].emplace_back(std::cref(action), state);
            }
        }
    }
    if (!groupedActions.empty()) menu.addSeparator();
    for (const auto& [group, actions] : groupedActions) {
        auto* submenu = menu.addMenu(utilqt::toQString(group));
        for (const auto& [actionRef, state] : actions) {
            const ModuleAction& moduleAction = actionRef;
            auto* action = submenu->addAction(utilqt::toQString(moduleAction.name));
            action->setDisabled(state == ModuleAction::State::Disabled);
            connect(action, &QAction::triggered, this,
                    util::exceptionGuarded([processor, moduleAction]() {
                        if (auto callback = moduleAction.get<ModuleAction::Type::Processor>()) {
                            (*callback)(*processor->getProcessor());
                        }
                    }));
        }
    }
}

void NetworkEditor::addCompositeMenuItems(
    QMenu& menu, const std::vector<Processor*>& selectedProcessors,
    const std::unordered_set<CompositeProcessor*>& selectedComposites) {
    auto* compAction =
        menu.addAction(QIcon(":/svgicons/composite-create-enabled.svg"), tr("&Create Composite"));
    connect(compAction, &QAction::triggered, this, util::exceptionGuarded([this]() {
                rendercontext::activateDefault();
                util::replaceSelectionWithCompositeProcessor(*network_);
            }));
    compAction->setEnabled(selectedProcessors.size() > 1);

    auto* expandAction =
        menu.addAction(QIcon(":/svgicons/composite-expand-enabled.svg"), tr("&Expand Composite"));
    connect(expandAction, &QAction::triggered, this, util::exceptionGuarded([selectedComposites]() {
                rendercontext::activateDefault();
                for (auto* p : selectedComposites) {
                    util::expandCompositeProcessorIntoNetwork(*p);
                }
            }));
    expandAction->setDisabled(selectedComposites.empty());

    auto* selectPropAction =
        menu.addAction(QIcon(":/svgicons/developermode.svg"), tr("Configure Properties"));
    selectPropAction->setEnabled(selectedComposites.size() == 1);
    connect(selectPropAction, &QAction::triggered, this,
            util::exceptionGuarded([this, selectedComposites]() {
                auto* dialog =
                    new SubPropertySelectionDialog(*selectedComposites.begin(), mainWindow_);
                dialog->show();
            }));

    auto* saveCompAction = menu.addAction(QIcon(":/svgicons/save.svg"), tr("&Save Composite"));
    connect(
        saveCompAction, &QAction::triggered, this, util::exceptionGuarded([selectedComposites]() {
            for (auto* p : selectedComposites) {
                const auto compDir = filesystem::getPath(PathType::Settings, "/composites", true);
                const auto filename = util::findUniqueIdentifier(
                    util::stripIdentifier(p->getDisplayName()),
                    [&](std::string_view basename) {
                        const auto path = compDir / fmt::format("{}.inv", basename);
                        return !std::filesystem::is_regular_file(path);
                    },
                    "");
                std::filesystem::create_directories(compDir);
                const auto path = compDir / (filename + ".inv");
                p->saveSubNetwork(path);
                log::info(
                    "Saved Composite to \"{}\".\nComposite is now available in the "
                    "Processor list (restart may be required).",
                    path);
            }
        }));
    saveCompAction->setDisabled(selectedComposites.empty());
}

void NetworkEditor::addSequenceMenuItems(
    QMenu& menu, const std::vector<Processor*>& selectedProcessors,
    const std::unordered_set<SequenceProcessor*>& selectedSequences) {
    auto* sequenceAction =
        menu.addAction(QIcon(":/svgicons/composite-create-enabled.svg"), tr("&Create Sequence"));
    connect(sequenceAction, &QAction::triggered, this, util::exceptionGuarded([this]() {
                rendercontext::activateDefault();
                util::replaceSelectionWithSequenceProcessor(*network_);
            }));
    sequenceAction->setEnabled(!selectedProcessors.empty());

    auto* expandAction =
        menu.addAction(QIcon(":/svgicons/composite-expand-enabled.svg"), tr("&Expand Sequence"));
    connect(expandAction, &QAction::triggered, this, util::exceptionGuarded([selectedSequences]() {
                rendercontext::activateDefault();
                for (const auto& p : selectedSequences) {
                    util::expandSequenceProcessorIntoNetwork(*p);
                }
            }));
    expandAction->setDisabled(selectedSequences.empty());

    auto* selectPropAction =
        menu.addAction(QIcon(":/svgicons/developermode.svg"), tr("Configure Properties"));
    selectPropAction->setEnabled(selectedSequences.size() == 1);
    connect(selectPropAction, &QAction::triggered, this,
            util::exceptionGuarded([this, selectedSequences]() {
                auto* dialog =
                    new SubPropertySelectionDialog(*selectedSequences.begin(), mainWindow_);
                dialog->show();
            }));
}

// NOLINTNEXTLINE(readability-function-cognitive-complexity)
void NetworkEditor::addNetworkAnnotationMenuItems(
    QMenu& menu, const std::vector<Processor*>& selectedProcessors,
    const std::unordered_set<size_t>& selectedAnnotations) {

    const auto matchingAnnotations =
        selectedAnnotations | std::views::filter([&](auto index) {
            return mainWindow_->getInviwoApplication()->getNetworkAnnotations().matches(
                index, selectedProcessors);
        }) |
        std::ranges::to<std::vector>();

    if (matchingAnnotations.empty() && !selectedProcessors.empty()) {
        const auto* action =
            menu.addAction(QIcon(":/svgicons/composite-create-enabled.svg"), tr("&Add Annotation"));
        connect(action, &QAction::triggered, this,
                util::exceptionGuarded([this, &selectedProcessors]() {
                    const std::span<const Processor* const> processors{selectedProcessors};

                    auto& annotations =
                        mainWindow_->getInviwoApplication()->getNetworkAnnotations();

                    const size_t annotationIndex = annotations.add(processors);
                    const auto& annotation = annotations.getAnnotation(annotationIndex);
                    clearSelection();
                    if (auto* item = annotations_.getGraphicsItem(annotationIndex)) {
                        item->setSelected(true);
                    }
                    mainWindow_->getNetworkAnnotationWidget()->showAnnotation(annotationIndex,
                                                                              annotation);
                }));
    }

    if (!selectedProcessors.empty()) {
        auto* addMenu = menu.addMenu(tr("Add &Processors to"));
        const auto& annotations = mainWindow_->getInviwoApplication()->getNetworkAnnotations();
        for (const auto annotationIndex : std::views::iota(0uz, annotations.size())) {
            const auto& annotation = annotations.getAnnotation(annotationIndex);

            const auto* action = addMenu->addAction(utilqt::toQString(
                annotation.title.value_or(fmt::format("Annotation {}", annotationIndex + 1))));
            connect(
                action, &QAction::triggered, this,
                util::exceptionGuarded([this, annotationIndex, selectedProcessors]() {
                    auto* item = annotations_.getGraphicsItem(annotationIndex);
                    auto& annotationManager =
                        mainWindow_->getInviwoApplication()->getNetworkAnnotations();
                    auto annotation = annotationManager.getAnnotation(annotationIndex);
                    annotation.addProcessors(selectedProcessors);

                    if (item) {
                        item->setSelected(false);
                    }
                    annotationManager.update(annotationIndex, annotation);

                    if (item) {
                        item->setSelected(true);
                    }
                    mainWindow_->getNetworkAnnotationWidget()->showAnnotation(
                        annotationIndex,
                        mainWindow_->getInviwoApplication()->getNetworkAnnotations().getAnnotation(
                            annotationIndex));
                }));
        }
    }

    if (!selectedAnnotations.empty()) {
        if (!selectedProcessors.empty()) {
            auto* removeMenu = menu.addMenu(tr("&Remove Processors from"));
            for (const auto annotationIndex : selectedAnnotations) {
                const auto& annotation =
                    mainWindow_->getInviwoApplication()->getNetworkAnnotations().getAnnotation(
                        annotationIndex);

                const auto* action = removeMenu->addAction(utilqt::toQString(
                    annotation.title.value_or(fmt::format("Annotation {}", annotationIndex + 1))));
                connect(action, &QAction::triggered, this,
                        util::exceptionGuarded([this, annotationIndex, selectedProcessors]() {
                            auto* item = annotations_.getGraphicsItem(annotationIndex);
                            auto& annotationManager =
                                mainWindow_->getInviwoApplication()->getNetworkAnnotations();
                            auto annotation = annotationManager.getAnnotation(annotationIndex);
                            annotation.removeProcessors(selectedProcessors);

                            if (item) {
                                item->setSelected(false);
                            }
                            // keep track of whether the annotation is empty since update() will
                            // remove annotations with no processors
                            const bool empty = annotation.processors.empty();
                            annotationManager.update(annotationIndex, annotation);

                            if (!empty) {
                                if (item) {
                                    item->setSelected(true);
                                }
                                mainWindow_->getNetworkAnnotationWidget()->showAnnotation(
                                    annotationIndex, mainWindow_->getInviwoApplication()
                                                         ->getNetworkAnnotations()
                                                         .getAnnotation(annotationIndex));
                            }
                        }));
            }
        }

        auto* editMenu = menu.addMenu(tr("&Edit Annotations"));
        for (const auto annotationIndex : selectedAnnotations) {
            const auto& annotation =
                mainWindow_->getInviwoApplication()->getNetworkAnnotations().getAnnotation(
                    annotationIndex);

            const auto* action = editMenu->addAction(utilqt::toQString(
                annotation.title.value_or(fmt::format("Annotation {}", annotationIndex + 1))));
            connect(
                action, &QAction::triggered, this,
                util::exceptionGuarded([this, annotationIndex]() {
                    if (auto* item = annotations_.getGraphicsItem(annotationIndex)) {
                        item->setSelected(true);
                    }
                    mainWindow_->getNetworkAnnotationWidget()->showAnnotation(
                        annotationIndex,
                        mainWindow_->getInviwoApplication()->getNetworkAnnotations().getAnnotation(
                            annotationIndex));
                }));
        }

        auto* deleteMenu = menu.addMenu(tr("&Delete Annotations"));
        for (const auto annotationIndex : selectedAnnotations) {
            const auto& annotation =
                mainWindow_->getInviwoApplication()->getNetworkAnnotations().getAnnotation(
                    annotationIndex);

            const auto* action = deleteMenu->addAction(utilqt::toQString(
                annotation.title.value_or(fmt::format("Annotation {}", annotationIndex + 1))));
            connect(action, &QAction::triggered, this,
                    util::exceptionGuarded([this, annotationIndex]() {
                        mainWindow_->getInviwoApplication()->getNetworkAnnotations().remove(
                            annotationIndex);
                        mainWindow_->getNetworkAnnotationWidget()->hideAnnotation(annotationIndex);
                    }));
        }
    }
}

void NetworkEditor::addCopyPasteMenuItems(QMenu& menu, const QList<QGraphicsItem*>& activeItems,
                                          const ivec2& position) {
    auto* cutAction = menu.addAction(QIcon(":/svgicons/edit-cut.svg"), tr("Cu&t"));
    cutAction->setEnabled(!activeItems.empty());
    connect(cutAction, &QAction::triggered, this,
            util::exceptionGuarded([this, items = activeItems]() {
                auto mimeData = cut(items);
                QApplication::clipboard()->setMimeData(mimeData.release());
            }));

    auto* copyAction = menu.addAction(QIcon(":/svgicons/edit-copy.svg"), tr("&Copy"));
    copyAction->setEnabled(!activeItems.empty());
    connect(copyAction, &QAction::triggered, this,
            util::exceptionGuarded([this, items = activeItems]() {
                auto mimeData = copy(items);
                QApplication::clipboard()->setMimeData(mimeData.release());
            }));

    auto* pasteAction = menu.addAction(QIcon(":/svgicons/edit-paste.svg"), tr("&Paste"));
    const auto* mimeData = QApplication::clipboard()->mimeData();
    pasteAction->setEnabled(mimeData->formats().contains(utilqt::toQString(getMimeTag())) ||
                            mimeData->formats().contains(QString("text/plain")));
    connect(pasteAction, &QAction::triggered, this, util::exceptionGuarded([this, position]() {
                if (const auto* mimeData = QApplication::clipboard()->mimeData()) {
                    paste(*mimeData, position);
                }
            }));
}

void NetworkEditor::contextMenuEvent(QGraphicsSceneContextMenuEvent* e) {
    QMenu menu;

    const auto clickedOnItems = items(e->scenePos());
    const auto activeItems = [&]() {
        auto temp = selectedItems();
        temp.append(clickedOnItems);
        std::ranges::sort(temp);
        const auto ret = std::ranges::unique(temp);
        temp.erase(ret.begin(), ret.end());
        return temp;
    }();

    const auto activeProcessors = activeItems | std::views::transform([](auto* p) {
                                      return qgraphicsitem_cast<ProcessorGraphicsItem*>(p);
                                  }) |
                                  std::views::filter([](auto* p) { return p != nullptr; }) |
                                  std::views::transform([](auto* p) { return p->getProcessor(); }) |
                                  std::ranges::to<std::vector>();

    for (auto* item : clickedOnItems) {
        if (auto* outport = qgraphicsitem_cast<ProcessorOutportGraphicsItem*>(item)) {
            addVisualizers(menu, outport);
            break;

        } else if (auto* inport = qgraphicsitem_cast<ProcessorInportGraphicsItem*>(item)) {
            if (inport->getPort()->isConnected()) {
                auto* port = inport->getConnections().front()->getOutportGraphicsItem();
                addVisualizers(menu, port);
            }
            break;

        } else if (const auto* connection = qgraphicsitem_cast<ConnectionGraphicsItem*>(item)) {
            auto* port = connection->getOutportGraphicsItem();
            addVisualizers(menu, port);
            break;

        } else if (auto* processor = qgraphicsitem_cast<ProcessorGraphicsItem*>(item)) {
            addProcessorMenuItems(menu, processor);
            break;

        } else if (const auto* link = qgraphicsitem_cast<LinkConnectionGraphicsItem*>(item)) {
            const auto* editLink = menu.addAction(tr("Edit Links"));
            connect(editLink, &QAction::triggered, util::exceptionGuarded([this, link]() {
                        showLinkDialog(link->getSrcProcessorGraphicsItem()->getProcessor(),
                                       link->getDestProcessorGraphicsItem()->getProcessor());
                    }));
            break;
        }
    }

    if (activeProcessors.size() == 2) {
        menu.addSeparator();
        const auto* editLink = menu.addAction(tr("Make Link"));
        connect(editLink, &QAction::triggered,
                util::exceptionGuarded([this, p0 = activeProcessors[0],
                                        p1 = activeProcessors[1]]() { showLinkDialog(p0, p1); }));
    }

    menu.addSeparator();

    const auto activeAnnotations =
        activeItems |
        std::views::transform([this](auto* item) { return annotations_.getIndex(item); }) |
        std::views::filter([](std::optional<size_t> index) { return index.has_value(); }) |
        std::views::transform([](auto&& index) { return *index; }) |
        std::ranges::to<std::unordered_set>();

    addNetworkAnnotationMenuItems(*menu.addMenu("Annotations..."), activeProcessors,
                                  activeAnnotations);

    menu.addSeparator();

    const auto activeComposites =
        activeProcessors |
        std::views::transform([](auto* p) { return dynamic_cast<CompositeProcessor*>(p); }) |
        std::views::filter([](auto* p) { return p != nullptr; }) |
        std::ranges::to<std::unordered_set>();

    addCompositeMenuItems(menu, activeProcessors, activeComposites);

    menu.addSeparator();

    const auto activeSequences =
        activeProcessors |
        std::views::transform([](auto* p) { return dynamic_cast<SequenceProcessor*>(p); }) |
        std::views::filter([](auto* p) { return p != nullptr; }) |
        std::ranges::to<std::unordered_set>();

    addSequenceMenuItems(menu, activeProcessors, activeSequences);

    menu.addSeparator();

    for (auto* item : clickedOnItems) {
        if (auto* outport = qgraphicsitem_cast<ProcessorOutportGraphicsItem*>(item)) {
            const auto* pathAction = menu.addAction(tr("Copy &Outport Path"));
            connect(pathAction, &QAction::triggered, this, util::exceptionGuarded([outport]() {
                        auto mimeData = createMimeData(
                            fmt::format(
                                "{}.{}.outports.{}",
                                outport->getPort()->getProcessor()->getNetwork()->getIdentifier(),
                                outport->getPort()->getProcessor()->getIdentifier(),
                                outport->getPort()->getIdentifier()),
                            std::to_array({QString("text/plain")}));
                        QApplication::clipboard()->setMimeData(mimeData.release());
                    }));
        } else if (auto* inport = qgraphicsitem_cast<ProcessorInportGraphicsItem*>(item)) {
            const auto* pathAction = menu.addAction(tr("Copy &Inport Path"));
            connect(pathAction, &QAction::triggered, this, util::exceptionGuarded([inport]() {
                        auto mimeData = createMimeData(
                            fmt::format(
                                "{}.{}.inports.{}",
                                inport->getPort()->getProcessor()->getNetwork()->getIdentifier(),
                                inport->getPort()->getProcessor()->getIdentifier(),
                                inport->getPort()->getIdentifier()),
                            std::to_array({QString("text/plain")}));
                        QApplication::clipboard()->setMimeData(mimeData.release());
                    }));
        } else if (const auto* processor = qgraphicsitem_cast<ProcessorGraphicsItem*>(item)) {
            const auto* pathAction = menu.addAction(tr("Copy &Processor Path"));
            connect(pathAction, &QAction::triggered, this, util::exceptionGuarded([processor]() {
                        auto mimeData = createMimeData(
                            fmt::format("{}.{}",
                                        processor->getProcessor()->getNetwork()->getIdentifier(),
                                        processor->getProcessor()->getIdentifier()),
                            std::to_array({QString("text/plain")}));
                        QApplication::clipboard()->setMimeData(mimeData.release());
                    }));
        }
    }

    addCopyPasteMenuItems(menu, activeItems, ivec2{utilqt::toGLM(e->scenePos())});

    menu.addSeparator();

    auto* deleteAction = menu.addAction(QIcon(":/svgicons/edit-delete.svg"), tr("&Delete"));
    deleteAction->setEnabled(!activeItems.empty());
    connect(deleteAction, &QAction::triggered, this,
            util::exceptionGuarded([this, items = activeItems]() { deleteItems(items); }));

    menu.exec(QCursor::pos());
    e->accept();
}

void NetworkEditor::showProcessorHelp(const std::string& classIdentifier, bool raise /*= false*/) {
    auto* help = mainWindow_->getHelpWidget();
    if (raise) {
        if (!help->isVisible()) help->show();
        help->raise();
    }
    help->showDocForClassName(classIdentifier);
}
#endif

void NetworkEditor::propagateEventToSelectedProcessorsAndSettings(KeyboardEvent& event) {
    try {
        for (auto& item : selectedItems()) {
            if (auto* pgi = qgraphicsitem_cast<ProcessorGraphicsItem*>(item)) {
                Processor* p = pgi->getProcessor();
                p->propagateEvent(&event, nullptr);
                if (event.hasBeenUsed()) return;
            }
        }

        for (auto* s : network_->getApplication()->getModuleSettings()) {
            s->invokeEvent(&event);
            if (event.hasBeenUsed()) return;
        }

    } catch (const Exception& e) {
        log::exception(e);
    }
}

void NetworkEditor::deleteSelection() { deleteItems(selectedItems()); }

void NetworkEditor::deleteItems(QList<QGraphicsItem*> items) {
    const NetworkLock lock(network_);
    rendercontext::activateDefault();

    // Remove Annotations
    util::erase_remove_if(items, [this](const QGraphicsItem* item) {
        if (const auto index = annotations_.getIndex(item); index.has_value()) {
            network_->getApplication()->getNetworkAnnotations().remove(*index);
            return true;
        } else {
            return false;
        }
    });

    // Remove Connections
    util::erase_remove_if(items, [this](QGraphicsItem* item) {
        if (auto* cgi = qgraphicsitem_cast<ConnectionGraphicsItem*>(item)) {
            removeConnection(cgi);
            return true;
        } else {
            return false;
        }
    });

    // Remove Links
    util::erase_remove_if(items, [this](QGraphicsItem* item) {
        if (auto* lgi = qgraphicsitem_cast<LinkConnectionGraphicsItem*>(item)) {
            removeLink(lgi);
            return true;
        } else {
            return false;
        }
    });

    // Remove Processors. It is important to remove processors last.
    util::erase_remove_if(items, [this](QGraphicsItem* item) {
        if (const auto* pgi = qgraphicsitem_cast<ProcessorGraphicsItem*>(item)) {
            network_->removeProcessor(pgi->getProcessor());
            return true;
        } else {
            return false;
        }
    });
}

std::unique_ptr<QMimeData> NetworkEditor::createMimeData(const std::string& content,
                                                         std::span<const QString> mimetypes) {
    const QByteArray byteArray(content.c_str(), static_cast<int>(content.length()));
    auto mimeData = std::make_unique<QMimeData>();
    for (const auto& type : mimetypes) {
        mimeData->setData(type, byteArray);
    }
    return mimeData;
}

std::unique_ptr<QMimeData> NetworkEditor::copyError(const QList<QGraphicsItem*>& items) {
    if (items.size() == 1) {
        if (const auto* error = qgraphicsitem_cast<ProcessorErrorItem*>(items.front())) {
            return createMimeData(utilqt::fromQString(error->text()),
                                  std::array{QString("text/plain")});
        }
    }
    return nullptr;
}

std::unique_ptr<QMimeData> NetworkEditor::copy() const { return copy(selectedItems()); }
std::unique_ptr<QMimeData> NetworkEditor::copy(const QList<QGraphicsItem*>& items) const {
    if (auto mimeData = copyError(items)) return mimeData;

    const auto processors = items | std::views::transform([](auto* p) {
                                return qgraphicsitem_cast<ProcessorGraphicsItem*>(p);
                            }) |
                            std::views::filter([](auto* p) { return p != nullptr; }) |
                            std::views::transform([](auto* p) { return p->getProcessor(); }) |
                            std::ranges::to<std::vector>();

    std::stringstream ss;
    util::serializePartial(network_, processors, ss, "");

    auto mimeData = createMimeData(
        ss.str(),
        std::array{QString("text/plain"), utilqt::toQString(NetworkEditor::getMimeTag())});

    pastePos_.first = false;

    return mimeData;
}

std::unique_ptr<QMimeData> NetworkEditor::cut() { return cut(selectedItems()); }
std::unique_ptr<QMimeData> NetworkEditor::cut(const QList<QGraphicsItem*>& items) {
    auto res = copy(items);
    deleteItems(items);
    return res;
}

void NetworkEditor::paste(const QMimeData& mimeData, const ivec2& position) {
    paste(mimeData,
          [position](const std::vector<Processor*>& added,
                     const std::vector<Processor*>& /*sources*/) -> ivec2 {
              const auto bounds = util::getBoundingBox(added);
              const ivec2 offset =
                  position - bounds.first + ivec2(0.5 * utilqt::toGLM(ProcessorGraphicsItem::size));
              const QPointF p = snapToGrid(utilqt::toQPoint(offset));
              return ivec2{static_cast<int>(p.x()), static_cast<int>(p.y())};
          });
}

void NetworkEditor::paste(const QMimeData& mimeData) {
    paste(
        mimeData,
        [this, current = network_->getProcessors()](
            const std::vector<Processor*>& added, const std::vector<Processor*>& sources) -> ivec2 {
            ivec2 offset{0, 0};

            if (!sources.empty()) {
                const auto srcPos = utilqt::toQPoint(util::getCenterPosition(sources));
                offset = utilqt::findSpaceForProcessors(srcPos, added, current);

            } else if (pastePos_.first) {
                const auto center = util::getCenterPosition(added);
                const auto bounds = util::getBoundingBox(added);
                pastePos_.second.x += (bounds.second.x - bounds.first.x) +
                                      static_cast<int>(ProcessorGraphicsItem::size.width()) +
                                      gridSpacing;
                offset = pastePos_.second - center;
            } else {  // add to bottom left
                const auto orgBounds = util::getBoundingBox(current);
                const auto center = util::getCenterPosition(added);
                const auto bounds = util::getBoundingBox(added);

                pastePos_.first = true;
                pastePos_.second = ivec2{orgBounds.first.x, orgBounds.second.y} +
                                   ivec2{(bounds.second.x - bounds.first.x) / 2,
                                         (bounds.second.y - bounds.first.y) / 2} +
                                   ivec2{0, gridSpacing} +
                                   ivec2{0, ProcessorGraphicsItem::size.height()};
                offset = pastePos_.second - center;
            }
            const QPointF p = snapToGrid(utilqt::toQPoint(offset));
            return ivec2{static_cast<int>(p.x()), static_cast<int>(p.y())};
        });
}

void NetworkEditor::ensureVisible(const std::vector<Processor*>& processors) const {
    if (processors.empty()) return;

    QRectF rect{};
    for (auto* item : processors) {
        const auto* pgi = getProcessorGraphicsItem(item);
        rect = rect.united(pgi->sceneBoundingRect());
    }
    for (auto* v : views()) {
        v->ensureVisible(rect);
    }
}

void NetworkEditor::ensureVisible(const QGraphicsItem* item) const {
    if (adjustSceneToChange_ && item && item->isVisible()) {
        for (auto* v : views()) {
            v->ensureVisible(item);
        }
    }
}

void NetworkEditor::paste(const QMimeData& mimeData, util::OffsetCallback offsetCallback) {
    QByteArray data;
    if (mimeData.formats().contains(utilqt::toQString(NetworkEditor::getMimeTag()))) {
        data = mimeData.data(utilqt::toQString(NetworkEditor::getMimeTag()));
    } else if (mimeData.formats().contains(QString("text/plain"))) {
        data = mimeData.data(QString("text/plain"));
    } else {
        return;
    }

    const NetworkLock lock{network_};
    try {
        const std::pmr::string xml{data.constData(), static_cast<size_t>(data.length())};
        // Activate the default context, might be needed in processor constructors.
        rendercontext::activateDefault();
        const auto added = util::appendPartialProcessorNetwork(
            network_, xml, "", network_->getApplication(), std::move(offsetCallback));

        clearSelection();
        for (auto* p : added) {
            auto* m = p->getMetaData<ProcessorMetaData>(ProcessorMetaData::classIdentifier);
            m->setSelected(true);
        }

        ensureVisible(added);

    } catch (const Exception&) {
        log::warn("Paste operation failed");
    }
}

void NetworkEditor::append(const std::filesystem::path& workspace) {
    const NetworkLock lock(network_);
    try {
        const auto added =
            util::appendProcessorNetwork(network_, workspace, network_->getApplication());
        ensureVisible(added);

    } catch (const Exception& e) {
        log::report(LogLevel::Error, e.getContext(), "Unable to append network {} due to {}",
                    workspace, e.getMessage());
    }

}  // namespace inviwo

void NetworkEditor::selectAll() {
    for (auto* i : items()) i->setSelected(true);
}

QPointF NetworkEditor::snapToGrid(QPointF pos) {
    QPointF result;

    const float ox = pos.x() > 0.0f ? 0.5f : -0.5f;
    const float oy = pos.y() > 0.0f ? 0.5f : -0.5f;

    result.setX((static_cast<int>(pos.x() / gridSpacing + ox)) * gridSpacing);
    result.setY((static_cast<int>(pos.y() / gridSpacing + oy)) * gridSpacing);
    return result;
}

void NetworkEditor::drawBackground(QPainter* painter, const QRectF& rect) {
    if (!backgroundVisible_) {
        return;
    }

    painter->save();
    painter->setWorldMatrixEnabled(true);
    painter->fillRect(rect, QColor(0x7d, 0x80, 0x83));
    const qreal left =
        static_cast<int>(rect.left()) - (static_cast<int>(rect.left()) % gridSpacing);
    const qreal top = static_cast<int>(rect.top()) - (static_cast<int>(rect.top()) % gridSpacing);
    QVarLengthArray<QLineF, 100> linesX;

    // NOLINTNEXTLINE(clang-analyzer-security.FloatLoopCounter)
    for (qreal x = left; x < rect.right(); x += gridSpacing) {
        linesX.append(QLineF(x, rect.top(), x, rect.bottom()));
    }
    QVarLengthArray<QLineF, 100> linesY;

    // NOLINTNEXTLINE(clang-analyzer-security.FloatLoopCounter)
    for (qreal y = top; y < rect.bottom(); y += gridSpacing) {
        linesY.append(QLineF(rect.left(), y, rect.right(), y));
    }

    painter->setPen(QColor(153, 153, 153));
    painter->drawLines(linesX.data(), static_cast<int>(linesX.size()));
    painter->drawLines(linesY.data(), static_cast<int>(linesY.size()));
    painter->restore();
}

void NetworkEditor::drawForeground(QPainter* /*painter*/, const QRectF& /*rect*/) {
    // For testing purposes only. Draw bounding rects around all graphics items
    /*
    QList<QGraphicsItem*> items = QGraphicsScene::items(Qt::DescendingOrder);
    painter->setPen(Qt::magenta);
    for (QList<QGraphicsItem*>::iterator it = items.begin(); it != items.end(); ++it) {
        QRectF br = (*it)->sceneBoundingRect();
        painter->drawRect(br);
    }
    painter->setPen(Qt::red);
    painter->drawRect(QGraphicsScene::itemsBoundingRect());
    */
}

void NetworkEditor::initiateConnection(ProcessorOutportGraphicsItem* item) {
    processorItem_ = nullptr;
    automation_.leave();
    const auto pos = item->mapToScene(item->rect().center());
    const auto color = item->getPort()->getColorCode();
    connectionOutDragHelper_->start(item, pos, color);
}

void NetworkEditor::initiateConnection(ProcessorInportGraphicsItem* item) {
    processorItem_ = nullptr;
    automation_.leave();
    const auto pos = item->mapToScene(item->rect().center());
    const auto color = item->getPort()->getColorCode();
    connectionInDragHelper_->start(item, pos, color);
}

void NetworkEditor::releaseConnection(ProcessorInportGraphicsItem* item) {
    processorItem_ = nullptr;
    automation_.leave();

    // remove the old connection and add a new connection curve to be connected.
    auto* oldConnection = item->getConnections()[0];
    auto* port = oldConnection->getOutportGraphicsItem();
    const auto pos = oldConnection->getEndPoint();
    const auto color = oldConnection->getOutport()->getColorCode();
    removeConnection(oldConnection);
    connectionOutDragHelper_->start(port, pos, color);
}

void NetworkEditor::initiateLink(ProcessorLinkGraphicsItem* item, QPointF pos) {
    processorItem_ = nullptr;
    automation_.leave();

    linkDragHelper_->start(item, pos);
}

void NetworkEditor::resetAllTimeMeasurements() {
#if IVW_PROFILING
    // Update the status items
    for (auto& elem : processorGraphicsItems_) {
        elem.second->resetTimeMeasurements();
    }
#endif
}

// Manage various tooltips.
void NetworkEditor::helpEvent(QGraphicsSceneHelpEvent* e) {
    const QList<QGraphicsItem*> graphicsItems = items(e->scenePos());
    for (auto* item : graphicsItems) {
        try {
            switch (item->type()) {
                case ProcessorGraphicsItem::Type:
                    qgraphicsitem_cast<ProcessorGraphicsItem*>(item)->showToolTip(e);
                    return;
                case ConnectionGraphicsItem::Type:
                    qgraphicsitem_cast<ConnectionGraphicsItem*>(item)->showToolTip(e);
                    return;
                case LinkConnectionGraphicsItem::Type:
                    qgraphicsitem_cast<LinkConnectionGraphicsItem*>(item)->showToolTip(e);
                    return;
                case ProcessorInportGraphicsItem::Type:
                    qgraphicsitem_cast<ProcessorInportGraphicsItem*>(item)->showToolTip(e);
                    return;
                case ProcessorOutportGraphicsItem::Type:
                    qgraphicsitem_cast<ProcessorOutportGraphicsItem*>(item)->showToolTip(e);
                    return;
            }
        } catch (const Exception& e) {
            log::exception(e);
            return;
        }
    }
    QGraphicsScene::helpEvent(e);
}

void NetworkEditor::onProcessorNetworkDidAddProcessor(Processor* processor) {
    addProcessorRepresentations(processor);
}

void NetworkEditor::onProcessorNetworkWillRemoveProcessor(Processor* processor) {
    removeProcessorRepresentations(processor);
}

void NetworkEditor::onProcessorNetworkDidAddConnection(const PortConnection& connection) {
    addConnectionGraphicsItem(connection);
}
void NetworkEditor::onProcessorNetworkWillRemoveConnection(const PortConnection& connection) {
    removeConnectionGraphicsItem(connection);
}

void NetworkEditor::onProcessorNetworkDidAddLink(const PropertyLink& propertyLink) {
    Processor* p1 = propertyLink.getSource()->getOwner()->getProcessor();
    Processor* p2 = propertyLink.getDestination()->getOwner()->getProcessor();
    auto* link = getLinkGraphicsItem(p1, p2);
    if (!link) {
        addLinkGraphicsItem(p1, p2);
    }
}

void NetworkEditor::onProcessorNetworkDidRemoveLink(const PropertyLink& propertyLink) {
    if (network_
            ->getLinksBetweenProcessors(propertyLink.getSource()->getOwner()->getProcessor(),
                                        propertyLink.getDestination()->getOwner()->getProcessor())
            .empty()) {
        removeLinkGraphicsItem(
            getLinkGraphicsItem(propertyLink.getSource()->getOwner()->getProcessor(),
                                propertyLink.getDestination()->getOwner()->getProcessor()));
    }
}

NetworkEditor::AdjustSceneToChangesBlocker::AdjustSceneToChangesBlocker(NetworkEditor& network)
    : network_(network) {
    network_.adjustSceneToChange_ = false;
}

NetworkEditor::AdjustSceneToChangesBlocker::~AdjustSceneToChangesBlocker() {
    network_.adjustSceneToChange_ = true;
    network_.updateSceneSize();
}

}  // namespace inviwo
