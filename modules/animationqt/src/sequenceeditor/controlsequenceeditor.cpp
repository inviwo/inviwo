/*********************************************************************************
 *
 * Inviwo - Interactive Visualization Workshop
 *
 * Copyright (c) 2018-2026 Inviwo Foundation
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

#include <modules/animationqt/sequenceeditor/controlsequenceeditor.h>

#include <modules/animation/datastructures/animationtime.h>
#include <modules/animation/datastructures/controlkeyframe.h>
#include <modules/animation/datastructures/keyframe.h>
#include <modules/animation/datastructures/keyframeobserver.h>
#include <modules/animation/datastructures/keyframesequence.h>
#include <modules/animation/datastructures/track.h>
#include <modules/animationqt/sequenceeditor/sequenceeditorwidget.h>
#include <modules/qtwidgets/inviwoqtutils.h>
#include <modules/qtwidgets/numberwidget.h>
#include <modules/qtwidgets/properties/propertywidgetqt.h>

#include <cstddef>

#include <QComboBox>
#include <QFont>
#include <QHBoxLayout>
#include <QLabel>
#include <QVBoxLayout>
#include <QWidget>

namespace inviwo::animation {

namespace {

class ControlEditorWidget : public QWidget, public KeyframeObserver {
public:
    ControlEditorWidget(Keyframe& keyframe, SequenceEditorWidget* parent)
        : QWidget(parent)
        , keyframe_(keyframe)
        , sequenceEditorWidget_(parent)
        , actionWidget_(new QComboBox())
        , jump_(new NumberWidget<double>{NumberWidgetConfig{
              .interaction = NumberWidgetConfig::Interaction::Dragging, .barVisible = false}})
        , time_(SequenceEditorWidget::makeTime(keyframe_)) {

        auto& ctrlKey = dynamic_cast<ControlKeyframe&>(keyframe);

        setObjectName("KeyframeEditorWidget");
        setVisible(keyframe_.isSelected());
        keyframe.addObserver(this);

        const auto space = utilqt::refSpacePx(this);
        setContentsMargins(space, space, space, space);

      
        actionWidget_->addItems({"Pause", "Jump To"});
        actionWidget_->setCurrentIndex(static_cast<int>(ctrlKey.getAction()));
        
        jump_->setValue(ctrlKey.getTime().count());
        jump_->setIncrement(0.1);
        jump_->setMinValue(0.0, ConstraintBehavior::Immutable);
        jump_->setMaxValue(std::numeric_limits<double>::max(), ConstraintBehavior::Ignore);
        jump_->setToolTip("Time");
        jump_->setPostfix("s");
        
        connect(jump_, &NumberWidget<double>::valueChanged, this,
                [&ctrlKey, this]() { ctrlKey.setJumpTime(Seconds{jump_->getValue()}); });
        connect(jump_, &NumberWidget<double>::editingFinished, this,
                [&ctrlKey, this]() { ctrlKey.setJumpTime(Seconds{jump_->getValue()}); });

        auto* jumpWidget = new QWidget();
        jumpWidget->setLayout(SequenceEditorWidget::makeRow(this, "Destination", jump_));
        connect(actionWidget_, &QComboBox::activated, this, [jumpWidget, &ctrlKey](int idx) {
            ctrlKey.setAction(static_cast<ControlAction>(idx));
            jumpWidget->setVisible(ctrlKey.getAction() == ControlAction::Jump);
        });

        auto* layout = new QVBoxLayout();
        PropertyWidgetQt::setSpacingAndMargins(this, layout);
        layout->addLayout(SequenceEditorWidget::makeRow(this, "Time", time_));
        layout->addLayout(SequenceEditorWidget::makeRow(this, "Action", actionWidget_));
        layout->addWidget(jumpWidget);

        setLayout(layout);

        jumpWidget->setVisible(ctrlKey.getAction() == ControlAction::Jump);
    }
    virtual ~ControlEditorWidget() = default;

    virtual void onKeyframeTimeChanged(Keyframe* key, Seconds) override {
        time_->setValue(key->getTime().count());
        sequenceEditorWidget_->setReorderNeeded();
    }

    Keyframe& getKeyframe() { return keyframe_; }

    virtual void onKeyframeSelectionChanged(Keyframe* key) override {
        setVisible(key->isSelected());
        sequenceEditorWidget_->updateVisibility();
    }

private:
    Keyframe& keyframe_;
    SequenceEditorWidget* sequenceEditorWidget_{nullptr};

    QComboBox* actionWidget_{nullptr};
    NumberWidget<double>* jump_{nullptr};
    NumberWidget<double>* time_{nullptr};
};

}  // namespace

ControlSequenceEditor::ControlSequenceEditor(KeyframeSequence& sequence, Track& track,
                                             AnimationManager& manager, QWidget* parent)
    : SequenceEditorWidget(sequence, track, manager, parent) {

    for (size_t i = 0; i < sequence_.size(); i++) {
        onKeyframeAdded(&sequence_[i], &sequence_);
    }

    auto* layout = makeLayout();
    layout->addWidget(makeTitle(track_.getName()));
    layout->addWidget(makeKeyframesWidget());
    setLayout(layout);

    updateVisibility();
}

QWidget* ControlSequenceEditor::create(Keyframe* key) {
    return new ControlEditorWidget(*key, this);
}

std::string ControlSequenceEditor::classIdentifier() {
    return "org.inviwo.animation.ControlSequenceEditor";
}

}  // namespace inviwo::animation
