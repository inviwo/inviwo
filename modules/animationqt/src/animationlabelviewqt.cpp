/*********************************************************************************
 *
 * Inviwo - Interactive Visualization Workshop
 *
 * Copyright (c) 2016-2026 Inviwo Foundation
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

#include <modules/animationqt/animationlabelviewqt.h>

#include <inviwo/core/common/inviwoapplication.h>
#include <inviwo/core/network/networkutils.h>
#include <inviwo/core/network/processornetwork.h>
#include <inviwo/core/processors/processorutils.h>
#include <inviwo/core/properties/property.h>
#include <inviwo/core/properties/propertyowner.h>
#include <inviwo/core/util/indirectiterator.h>
#include <modules/animation/animationcontroller.h>
#include <modules/animation/animationcontrollerobserver.h>
#include <modules/animation/datastructures/animation.h>
#include <modules/animation/datastructures/propertytrack.h>
#include <modules/animation/datastructures/track.h>
#include <modules/animationqt/trackcontrolswidgetqt.h>
#include <modules/animationqt/widgets/editorconstants.h>
#include <modules/qtwidgets/inviwoqtutils.h>

#include <QAbstractItemView>
#include <QAction>
#include <QFlags>
#include <QIcon>
#include <QItemSelection>
#include <QItemSelectionModel>
#include <QKeySequence>
#include <QList>
#include <QModelIndex>
#include <QModelIndexList>
#include <QSize>
#include <QStandardItem>
#include <QStandardItemModel>
#include <QString>
#include <QVariant>
#include <Qt>
#include <QScrollBar>
#include <QDragEnterEvent>
#include <QDragLeaveEvent>
#include <QDragMoveEvent>
#include <QDropEvent>

class QModelIndex;
class QObject;
class QWidget;

namespace inviwo {

class Processor;

namespace animation {

// Simply stores the pointer to the item's Track
class TrackItem : public QStandardItem {
public:
    explicit TrackItem(Track* track)
        : QStandardItem(utilqt::toQString(track->getName())), track_(track) {}

    Track* track_;
};

class AnimationLabelModelQt : public QStandardItemModel {
public:
    explicit AnimationLabelModelQt(QObject* parent) : QStandardItemModel(parent) {
        setColumnCount(1);
    }

    virtual Qt::ItemFlags flags(const QModelIndex&) const override {
        return Qt::ItemIsSelectable | Qt::ItemIsDragEnabled | Qt::ItemIsEnabled;
    }
    virtual QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override {
        if (role == Qt::SizeHintRole) {
            return QSize(200, 31);
        }
        if (role == Qt::DisplayRole) {
            return QVariant{};
        }
        return QStandardItemModel::data(index, role);
    }
};

AnimationLabelViewQt::AnimationLabelViewQt(AnimationController& controller)
    : QListView(), controller_(controller), model_(new AnimationLabelModelQt(this)) {
    setMouseTracking(true);
    setSelectionBehavior(SelectRows);
    setMovement(Snap);
    setDragDropMode(InternalMove);
    setDragDropOverwriteMode(false);
    setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);

    setVerticalScrollBarPolicy(Qt::ScrollBarPolicy::ScrollBarAlwaysOff);
    setHorizontalScrollBarPolicy(Qt::ScrollBarPolicy::ScrollBarAlwaysOn);
    verticalScrollBar()->setTracking(true);

    setViewportMargins(0, timelineHeight, 0, 0);

    setModel(model_);

    controller_.AnimationControllerObservable::addObserver(this);
    Animation& animation = controller_.getAnimation();
    for (auto& track : animation) {
        onTrackAdded(&track);
    }
    animation.addObserver(this);

    connect(selectionModel(), &QItemSelectionModel::selectionChanged, this,
            [this](const QItemSelection& selected, const QItemSelection& /*deselected*/) {
                for (const auto& index : selected.indexes()) {
                    if (auto* tcw = static_cast<TrackControlsWidgetQt*>(indexWidget(index))) {
                        if (auto* propertytrack = dynamic_cast<BasePropertyTrack*>(&tcw->track())) {
                            // Deselect all processors first
                            util::setSelected(controller_.getInviwoApplication()
                                                  ->getProcessorNetwork()
                                                  ->getProcessors(),
                                              false);
                            auto* property = propertytrack->getProperty();
                            // Select the processor the selected property belongs to
                            Processor* processor = property->getOwner()->getProcessor();
                            util::setSelected(processor, true);
                        }
                    }
                }
            });

    auto* deleteAction = new QAction(QIcon(":/svgicons/edit-delete.svg"), tr("&Delete"), this);
    deleteAction->setShortcuts(QKeySequence::Delete);
    deleteAction->setShortcutContext(Qt::WidgetWithChildrenShortcut);
    addAction(deleteAction);
    connect(deleteAction, &QAction::triggered, this, [this]() {
        auto& animation = controller_.getAnimation();
        for (const auto& index : selectionModel()->selection().indexes()) {
            animation.remove(static_cast<TrackItem*>(model_->itemFromIndex(index))->track_);
        }
    });
}

void AnimationLabelViewQt::onTrackAdded(Track* track) {
    QList<QStandardItem*> row;
    auto* item = new TrackItem(track);
    row.append(item);
    QWidget* widget = new TrackControlsWidgetQt(item, *track, controller_);
    model_->appendRow(row);
    const auto index = model_->indexFromItem(item);
    setIndexWidget(index, widget);
}

void AnimationLabelViewQt::onTrackRemoved(Track* track) {
    const QModelIndex parent = QModelIndex();
    for (int r = 0; r < model_->rowCount(parent); ++r) {
        const QModelIndex index = model_->index(r, 0, parent);
        if (static_cast<TrackItem*>(model_->itemFromIndex(index))->track_ == track) {
            model_->removeRow(r, parent);
            break;
        }
    }
}

void AnimationLabelViewQt::onAnimationChanged(AnimationController*, Animation* oldAnim,
                                              Animation* newAnim) {
    oldAnim->removeObserver(this);
    model_->clear();

    for (auto& track : *newAnim) {
        onTrackAdded(&track);
    }

    newAnim->addObserver(this);
}

void AnimationLabelViewQt::dragEnterEvent(QDragEnterEvent* event) {
    // Only accept PropertyWidgets from a processor
    auto* source = dynamic_cast<PropertyWidget*>(event->source());
    event->setAccepted(source != nullptr && source->getProperty() != nullptr &&
                       source->getProperty()->getOwner()->getProcessor() != nullptr);
}
void AnimationLabelViewQt::dragLeaveEvent(QDragLeaveEvent* event) {
    QListView::dragLeaveEvent(event);
}
void AnimationLabelViewQt::dragMoveEvent(QDragMoveEvent* event) { QListView::dragMoveEvent(event); }
void AnimationLabelViewQt::dropEvent(QDropEvent* event) {
    if (auto* source = dynamic_cast<PropertyWidget*>(event->source())) {
        if (event->modifiers() & Qt::ControlModifier) {
            controller_.getAnimation().addKeyframeSequence(source->getProperty(), Seconds(0));
        } else {
            controller_.getAnimation().addKeyframe(source->getProperty(), Seconds(0));
        }
        event->acceptProposedAction();
    }
}

}  // namespace animation

}  // namespace inviwo
