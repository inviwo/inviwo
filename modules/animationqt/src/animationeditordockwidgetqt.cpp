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

#include <modules/animationqt/animationeditordockwidgetqt.h>

#include <inviwo/core/common/inviwoapplication.h>
#include <inviwo/core/network/workspacemanager.h>
#include <inviwo/core/network/processornetwork.h>
#include <inviwo/core/properties/propertywidgetfactory.h>
#include <inviwo/core/processors/processor.h>
#include <inviwo/core/processors/processorwidget.h>
#include <inviwo/core/util/filedialogstate.h>
#include <inviwo/core/util/filesystem.h>
#include <inviwo/core/util/logcentral.h>
#include <inviwo/core/util/pathtype.h>
#include <inviwo/core/util/raiiutils.h>
#include <modules/animation/animationcontroller.h>
#include <modules/animation/animationcontrollerobserver.h>
#include <modules/animation/animationmanager.h>
#include <modules/animation/datastructures/animation.h>
#include <modules/animation/datastructures/animationstate.h>
#include <modules/animation/datastructures/animationtime.h>
#include <modules/animation/datastructures/controltrack.h>
#include <modules/animation/mainanimation.h>
#include <modules/animation/workspaceanimations.h>
#include <modules/animationqt/animationeditorqt.h>
#include <modules/animationqt/animationlabelviewqt.h>
#include <modules/animationqt/animationviewqt.h>
#include <modules/animationqt/sequenceeditor/sequenceeditorpanel.h>
#include <modules/animationqt/workspaceanimationsmodel.h>
#include <modules/qtwidgets/inviwodockwidget.h>
#include <modules/qtwidgets/inviwoeditmenu.h>
#include <modules/qtwidgets/inviwofiledialog.h>
#include <modules/qtwidgets/inviwoqtutils.h>
#include <modules/qtwidgets/properties/propertywidgetqt.h>
#include <modules/qtwidgets/textlabeloverlay.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <exception>
#include <fstream>
#include <iterator>
#include <utility>
#include <vector>

#include <QAction>
#include <QApplication>
#include <QClipboard>
#include <QComboBox>
#include <QFrame>
#include <QGridLayout>
#include <QIcon>
#include <QLayout>
#include <QList>
#include <QMainWindow>
#include <QScrollBar>
#include <QSignalBlocker>
#include <QSize>
#include <QSizeF>
#include <QSizePolicy>
#include <QSplitter>
#include <QString>
#include <QStringList>
#include <QToolBar>
#include <Qt>
#include <QtGlobal>
#include <QMimeData>
#include <fmt/base.h>
#include <fmt/std.h>

class QWidget;

namespace inviwo {

class Property;

namespace animation {

namespace {

TextLabelOverlay* createTextLabelOverlay(QWidget* parent) {
    auto* overlay = new TextLabelOverlay(parent);
    auto* grid = new QGridLayout(parent);
    const auto space = utilqt::refSpacePx(parent);
    grid->setContentsMargins(space, space, space, space);
    grid->addWidget(overlay, 0, 0, Qt::AlignTop | Qt::AlignLeft);
    auto sp = overlay->sizePolicy();
    sp.setHorizontalStretch(10);
    sp.setHorizontalPolicy(QSizePolicy::Expanding);
    overlay->setSizePolicy(sp);
    return overlay;
}

QComboBox* createAnimationsList(WorkspaceAnimations& animations, QWidget* parent) {
    auto list = new QComboBox(parent);
    list->setSizeAdjustPolicy(QComboBox::AdjustToContents);
    list->setInsertPolicy(QComboBox::InsertAtCurrent);
    list->setEditable(true);
    list->setModel(new AnimationsModel(animations, list));

    QObject::connect(list, QOverload<int>::of(&QComboBox::currentIndexChanged),
                     [ani = &animations](int index) {
                         if (index >= 0 && std::cmp_less(index, ani->size())) {
                             ani->setMainAnimation((*ani)[index]);
                         }
                     });

    return list;
}

QAction* createPlayPause(AnimationController& controller) {
    QIcon icon;
    icon.addFile(":/animation/icons/arrow_play_player_record_right_start_icon_128.svg", QSize(),
                 QIcon::Normal, QIcon::Off);
    icon.addFile(":/animation/icons/film_movie_pause_player_sound_icon_128.svg", QSize(),
                 QIcon::Normal, QIcon::On);
    auto action = new QAction(icon, "Play/Pause");
    action->setShortcuts({Qt::Key_P, Qt::Key_Space});
    action->setCheckable(true);
    action->setChecked(controller.getState() == AnimationState::Playing);
    action->setShortcutContext(Qt::WidgetWithChildrenShortcut);
    action->setToolTip("Play/Pause");

    QObject::connect(action, &QAction::triggered, [ctrl = &controller]() {
        if (ctrl->getState() == AnimationState::Playing) {
            ctrl->pause();
        } else if (ctrl->getState() == AnimationState::Paused) {
            ctrl->play();
        }
    });
    return action;
}

}  // namespace

AnimationEditorDockWidgetQt::AnimationEditorDockWidgetQt(WorkspaceAnimations& animations,
                                                         AnimationManager& manager,
                                                         const std::string& widgetName,
                                                         TrackWidgetQtFactory& widgetFactory,
                                                         SequenceEditorFactory& editorFactory,
                                                         InviwoEditMenu* editMenu, QWidget* parent)
    : InviwoDockWidget(utilqt::toQString(widgetName), parent, "AnimationEditorWidget")
    , animations_(animations)
    , controller_{animations_.getMainAnimation().getController()}
    , manager_{manager}
    , animationsList_{createAnimationsList(animations_, this)}
    , playPause_{createPlayPause(controller_)}
    , animationEditor_{std::make_unique<AnimationEditorQt>(
          controller_, widgetFactory, manager.getTrackFactory(),
          [this](std::string_view text, std::chrono::milliseconds fade) {
              overlay_->setText(text, fade);
          })}
    , animationView_{new AnimationViewQt(controller_, animationEditor_.get())}
    , overlay_{createTextLabelOverlay(animationView_->viewport())}
    , sequenceEditorView_{new SequenceEditorPanel(controller_, manager, editorFactory, this)}
    , mainWindow_{new QMainWindow()} {

    setAllowedAreas(Qt::BottomDockWidgetArea);

    setFloating(true);
    setSticky(true);

    setWindowIcon(
        QIcon(":/animation/icons/arrow_next_player_previous_recording_right_icon_128.png"));

    mainWindow_->setContextMenuPolicy(Qt::NoContextMenu);
    setWidget(mainWindow_);

    // right part

    auto* optionLayout = sequenceEditorView_->getOptionLayout();
    // Settings for the controller
    const auto* factory = InviwoApplication::getPtr()->getPropertyWidgetFactory();
    for (auto* property : controller_.getProperties()) {
        auto propWidget = factory->create(property);
        auto* propWidgetQt = static_cast<PropertyWidgetQt*>(propWidget.release());
        optionLayout->addWidget(propWidgetQt);
        propWidgetQt->initState();
    }

    parentCallback = controller_.parentWidget.onChangeScoped([this]() {
        const auto id = controller_.parentWidget.get();
        if (id.empty()) {
            if (auto* mw = utilqt::getApplicationMainWindow()) {
                setParent(mw);
                mw->addDockWidget(Qt::LeftDockWidgetArea, this);
                setFloating(true);
            } else {
                setParent(nullptr);
                setFloating(true);
            }
        } else if (const auto* p = controller_.getInviwoApplication()
                                       ->getProcessorNetwork()
                                       ->getProcessorByIdentifier(id)) {
            if (auto* parent = dynamic_cast<QMainWindow*>(p->getProcessorWidget())) {
                setParent(parent);
                parent->addDockWidget(Qt::BottomDockWidgetArea, this);
                connect(parent, &QMainWindow::destroyed, this, [this]() {
                    if (auto* mw = utilqt::getApplicationMainWindow()) {
                        setParent(mw);
                        mw->addDockWidget(Qt::LeftDockWidgetArea, this);
                        setFloating(true);
                    }
                });
            }
        }
    });

    // left part List widget of track labels
    auto* animationLabelView = new AnimationLabelViewQt(controller_);

    auto* splitter = new QSplitter();
    splitter->setMidLineWidth(0);
    splitter->setHandleWidth(1);
    splitter->setLineWidth(0);
    splitter->setFrameStyle(QFrame::NoFrame);
    splitter->addWidget(animationLabelView);
    splitter->addWidget(animationView_);
    splitter->addWidget(sequenceEditorView_);
    mainWindow_->setCentralWidget(splitter);

    connect(animationView_->verticalScrollBar(), &QScrollBar::valueChanged, this,
            [this, animationLabelView](auto val) {
                if (vScrolling_) return;
                const util::KeepTrueWhileInScope scrolling(&vScrolling_);
                const auto* vs = animationView_->verticalScrollBar();
                auto* ls = animationLabelView->verticalScrollBar();

                const double vSize = vs->maximum() - vs->minimum() + vs->pageStep();
                const double lSize = ls->maximum() - ls->minimum() + ls->pageStep();
                const auto lval = static_cast<int>(std::round(val * lSize / vSize));

                ls->setValue(lval);
            });
    connect(animationLabelView->verticalScrollBar(), &QScrollBar::valueChanged, this,
            [this, animationLabelView](auto val) {
                if (vScrolling_) return;
                const util::KeepTrueWhileInScope scrolling(&vScrolling_);
                auto* vs = animationView_->verticalScrollBar();
                const auto* ls = animationLabelView->verticalScrollBar();

                const double vSize = vs->maximum() - vs->minimum() + vs->pageStep();
                const double lSize = ls->maximum() - ls->minimum() + ls->pageStep();
                const auto vval = static_cast<int>(std::round(val * vSize / lSize));

                vs->setValue(vval);
            });

    {
        auto policy = animationLabelView->sizePolicy();
        policy.setHorizontalPolicy(QSizePolicy::MinimumExpanding);
        policy.setHorizontalStretch(0);
        animationLabelView->setSizePolicy(policy);
        animationLabelView->setMinimumWidth(150);
    }
    {
        auto policy = animationView_->sizePolicy();
        policy.setHorizontalPolicy(QSizePolicy::MinimumExpanding);
        policy.setHorizontalStretch(5);
        animationView_->setSizePolicy(policy);
        animationView_->setMinimumWidth(400);
    }
    {
        auto policy = sequenceEditorView_->sizePolicy();
        policy.setHorizontalPolicy(QSizePolicy::MinimumExpanding);
        policy.setHorizontalStretch(0);
        sequenceEditorView_->setSizePolicy(policy);
        sequenceEditorView_->setMinimumWidth(320);  // same as PropertyListWidget
    }

    auto* toolBar = new QToolBar();
    toolBar->setObjectName("AnimationToolBar");
    toolBar->setFloatable(false);
    toolBar->setMovable(false);
    mainWindow_->addToolBar(toolBar);

    {
        auto* newAction = new QAction(QIcon(":/svgicons/newfile.svg"), tr("&New Animation"), this);
        newAction->setToolTip("New Animation");
        addAction(newAction);
        connect(newAction, &QAction::triggered, this, [this]() {
            animationsList_->addItem(
                utilqt::toQString(fmt::format("Animation {}", animations_.size() + 1)));
            animationsList_->setCurrentIndex(animationsList_->count() - 1);
        });
        toolBar->addAction(newAction);
    }

    {
        auto* importAction =
            new QAction(QIcon(":/svgicons/open.svg"), tr("&Import Animation"), this);
        addAction(importAction);
        connect(importAction, &QAction::triggered, this, [this]() { importAnimation(); });
        toolBar->addAction(importAction);
    }

    {
        auto* deleteAction =
            new QAction(QIcon(":/animation/icons/trashcan.svg"), tr("&Remove Animation"), this);
        deleteAction->setToolTip("Remove Animation");
        addAction(deleteAction);
        connect(deleteAction, &QAction::triggered, this,
                [this]() { animationsList_->removeItem(animationsList_->currentIndex()); });
        toolBar->addAction(deleteAction);
    }

    {
        // Update currently selected index
        onAnimationChanged(&controller_, &animations_.getMainAnimation().get(),
                           &animations_.getMainAnimation().get());
        toolBar->addWidget(animationsList_);
    }

    toolBar->addSeparator();

    // Double click if less than 0.5 seconds since last press
    auto isKeyDoublePressed = [lastKeyEventTimestamp =
                                   std::chrono::system_clock::now()]() mutable -> bool {
        const auto timestamp = std::chrono::system_clock::now();
        const std::chrono::duration<double> doublePressThreshold(0.500);
        const bool isDoublePress = (timestamp - lastKeyEventTimestamp) < doublePressThreshold;
        lastKeyEventTimestamp = timestamp;
        return isDoublePress;
    };

    {
        auto* begin = toolBar->addAction(
            QIcon(":/animation/icons/arrow_media_next_player_previous_song_icon_128.svg"),
            "To Beginning");
        begin->setShortcutContext(Qt::WidgetWithChildrenShortcut);
        begin->setToolTip("To Beginning");
        mainWindow_->addAction(begin);
        connect(begin, &QAction::triggered,
                [&]() { controller_.eval(controller_.getCurrentTime(), Seconds(0.0)); });
    }

    {
        // For presentation, e.g, a clicker (Key_PageUp)
        auto* prevControlKeyframe = mainWindow_->addAction("Prev Control Keyframe");
        prevControlKeyframe->setShortcut(Qt::Key_PageUp);
        prevControlKeyframe->setShortcutContext(Qt::WidgetWithChildrenShortcut);
        prevControlKeyframe->setToolTip("Previous Control Keyframe");
        connect(prevControlKeyframe, &QAction::triggered, [&]() {
            if (isKeyDoublePressed()) {
                if (controller_.getAnimation().hasTrackType<ControlTrack>()) {
                    controller_.jumpToPrevKeyframe();
                } else {
                    controller_.jumpToPrevControlKeyframe();
                }
                controller_.pause();
            } else {
                switch (controller_.getState()) {
                    case AnimationState::Paused:
                        controller_.setPlaybackDirection(PlaybackDirection::Backward);
                        controller_.play();
                        break;
                    case AnimationState::Playing:   controller_.pause(); break;
                    case AnimationState::Rendering: break;
                    default:                        break;
                }
            }
        });
    }

    {
        auto* prev = toolBar->addAction(
            QIcon(":/animation/icons/arrow_arrows_direction_previous_icon_128.svg"), "Prev Key");
        prev->setShortcutContext(Qt::WidgetWithChildrenShortcut);
        prev->setToolTip("Prev Key");
        mainWindow_->addAction(prev);
        connect(prev, &QAction::triggered, [&]() { controller_.jumpToPrevKeyframe(); });
    }

    toolBar->addAction(playPause_);
    mainWindow_->addAction(playPause_);

    {
        auto* next = toolBar->addAction(
            QIcon(":/animation/icons/arrow_arrows_direction_next_previous_icon_128.svg"),
            "Next Key");
        next->setShortcutContext(Qt::WidgetWithChildrenShortcut);
        next->setToolTip("Next Key");
        mainWindow_->addAction(next);
        connect(next, &QAction::triggered, [&]() { controller_.jumpToNextKeyframe(); });
    }

    {
        // For presentation, e.g, clicker (Key_PageDown)
        auto* nextControlKeyframe = mainWindow_->addAction("Next Control Keyframe");
        nextControlKeyframe->setShortcut(Qt::Key_PageDown);
        nextControlKeyframe->setShortcutContext(Qt::WidgetWithChildrenShortcut);
        nextControlKeyframe->setToolTip("Next Control Keyframe");
        connect(nextControlKeyframe, &QAction::triggered, [&]() {
            if (isKeyDoublePressed()) {
                // Jump to next keyframe
                if (controller_.getAnimation().getTracksOfType<ControlTrack>().empty()) {
                    controller_.jumpToNextKeyframe();
                } else {
                    controller_.jumpToNextControlKeyframe();
                }
                controller_.pause();
            } else {
                switch (controller_.getState()) {
                    case AnimationState::Paused:
                        controller_.setPlaybackDirection(PlaybackDirection::Forward);
                        controller_.play();
                        break;
                    case AnimationState::Playing:   controller_.pause(); break;
                    case AnimationState::Rendering: break;
                    default:                        break;
                }
            }
        });
    }

    {
        auto* end = toolBar->addAction(
            QIcon(":/animation/icons/arrow_next_player_previous_icon_128.svg"), "To End");
        end->setShortcutContext(Qt::WidgetWithChildrenShortcut);
        end->setToolTip("To End");
        mainWindow_->addAction(end);
        connect(end, &QAction::triggered, [&]() {
            const auto endTime = controller_.getAnimation().getLastTime();
            controller_.eval(controller_.getCurrentTime(), endTime);
        });
    }

    toolBar->addSeparator();

    controller_.AnimationControllerObservable::addObserver(this);

    if (editMenu) {
        editActionsHandle_ = editMenu->registerItem(std::make_shared<MenuItem>(
            animationView_,
            [this](MenuItemType t) -> bool {
                switch (t) {
                    case MenuItemType::cut:
                    case MenuItemType::copy:
                    case MenuItemType::del:   return !animationEditor_->selectedItems().empty();
                    case MenuItemType::paste: {
                        const auto* clipboard = QApplication::clipboard();
                        const auto* mimeData = clipboard->mimeData();
                        return mimeData->hasFormat(
                                   QString::fromUtf8(AnimationEditorQt::mimeKeyframes)) ||
                               mimeData->hasFormat(
                                   QString::fromUtf8(AnimationEditorQt::mimeKeyframeSequences));
                    }
                    case MenuItemType::select:
                    default:                   return false;
                }
            },
            [this](MenuItemType t) -> void {
                switch (t) {
                    case MenuItemType::cut:    animationEditor_->cut(); break;
                    case MenuItemType::copy:   animationEditor_->copy(); break;
                    case MenuItemType::paste:  animationEditor_->paste(); break;
                    case MenuItemType::del:    animationEditor_->deleteSelection(); break;
                    case MenuItemType::select:
                    default:                   break;
                }
            }));
    }

    loadState();
}

AnimationEditorDockWidgetQt::~AnimationEditorDockWidgetQt() = default;

void AnimationEditorDockWidgetQt::importAnimation() {
    InviwoFileDialog openFileDialog(this, "Import Animation ...", "animation");
    openFileDialog.addSidebarPath(PathType::Workspaces);
    openFileDialog.addExtension("inv", "Inviwo File");
    openFileDialog.setFileMode(FileMode::AnyFile);

    if (openFileDialog.exec() != 0) {
        const QString path = openFileDialog.selectedFiles().at(0);
        const std::filesystem::path fileName{utilqt::toPath(path)};
        if (!std::filesystem::is_regular_file(fileName)) {
            log::error("Could not find file: {}", fileName);
            return;
        }
        try {
            auto anim = std::ifstream(fileName);
            auto* app = InviwoApplication::getPtr();
            auto deserializer =
                app->getWorkspaceManager()->createWorkspaceDeserializer(anim, fileName);
            controller_.pause();
            const auto animations = manager_.import(deserializer);
            for (auto animation : animations) {
                animations_.add(std::move(animation));
            }
        } catch (const std::exception& ex) {
            log::exception(ex);
        }
    }
}

void AnimationEditorDockWidgetQt::closeEvent(QCloseEvent*) { controller_.pause(); }

QSize AnimationEditorDockWidgetQt::sizeHint() const {
    return utilqt::emToPx(this, QSizeF(100, 40));  // Default size
}

void AnimationEditorDockWidgetQt::onStateChanged(AnimationController*, AnimationState,
                                                 AnimationState newState) {
    if (newState == AnimationState::Playing) {
        const QSignalBlocker block(playPause_);
        playPause_->setChecked(true);
    } else if (newState == AnimationState::Paused) {
        const QSignalBlocker block(playPause_);
        playPause_->setChecked(false);
    }
}

void AnimationEditorDockWidgetQt::onAnimationChanged(AnimationController*, Animation*,
                                                     Animation* newAnim) {

    if (const auto it = animations_.find(newAnim); it != animations_.end()) {
        const auto selectedIndex = static_cast<int>(std::distance(animations_.begin(), it));
        if (animationsList_->currentIndex() != selectedIndex) {
            animationsList_->setCurrentIndex(selectedIndex);
        }
    }
}

void AnimationEditorDockWidgetQt::getState(UnorderedStringMap<QVariant>& state) const {
    InviwoDockWidget::getState(state);
    // Store extra state
}

void AnimationEditorDockWidgetQt::setState(const UnorderedStringMap<QVariant>& state) {
    InviwoDockWidget::setState(state);
    // Set extra state
}

void AnimationEditorDockWidgetQt::saveState() {
    UnorderedStringMap<QVariant> state;
    getState(state);

    if (state.contains("sticky")) {
        animations_.setMetaData("sticky", state.at("sticky").toBool());
    }
    if (state.contains("floating")) {
        animations_.setMetaData("floating", state.at("floating").toBool());
    }
    if (state.contains("visible")) {
        animations_.setMetaData("visible", state.at("visible").toBool());
    }
    if (state.contains("size")) {
        animations_.setMetaData("size", utilqt::toGLM(state.at("size").toSize()));
    }
    if (state.contains("pos")) {
        animations_.setMetaData("pos", utilqt::toGLM(state.at("pos").toPoint()));
    }

    saveStateDefault(state);
}
void AnimationEditorDockWidgetQt::loadState() {
    UnorderedStringMap<QVariant> state;
    loadStateDefault(state);

    if (auto m = animations_.getMetaData<bool>("sticky")) {
        state["sticky"] = *m;
    }
    if (auto m = animations_.getMetaData<bool>("floating")) {
        state["floating"] = *m;
    }
    if (auto m = animations_.getMetaData<bool>("visible")) {
        state["visible"] = *m;
    }
    if (auto m = animations_.getMetaData<ivec2>("size")) {
        state["size"] = utilqt::toQSize(*m);
    }
    if (auto m = animations_.getMetaData<ivec2>("pos")) {
        state["pos"] = utilqt::toQPoint(*m);
    }

    InviwoDockWidget::setState(state);
}

}  // namespace animation

}  // namespace inviwo
