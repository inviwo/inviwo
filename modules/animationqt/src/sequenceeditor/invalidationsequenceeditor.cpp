/*********************************************************************************
 *
 * Inviwo - Interactive Visualization Workshop
 *
 * Copyright (c) 2022-2026 Inviwo Foundation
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

#include <modules/animationqt/sequenceeditor/invalidationsequenceeditor.h>

#include <modules/animation/datastructures/animationtime.h>
#include <modules/animation/datastructures/invalidationtrack.h>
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
#include <QLineEdit>

namespace inviwo::animation {

namespace {

class InvalidationEditorWidget : public QWidget, public KeyframeObserver {
public:
    InvalidationEditorWidget(Keyframe& keyframe, SequenceEditorWidget* parent)
        : QWidget(parent)
        , keyframe_(keyframe)
        , sequenceEditorWidget_(parent)
        , time_(SequenceEditorWidget::makeTime(keyframe_)) {

        setObjectName("KeyframeEditorWidget");
        setVisible(keyframe_.isSelected());
        keyframe.addObserver(this);

        const auto space = utilqt::refSpacePx(this);
        setContentsMargins(space, space, space, space);

        auto* layout = new QVBoxLayout();
        PropertyWidgetQt::setSpacingAndMargins(this, layout);
        layout->addLayout(SequenceEditorWidget::makeRow(this, "Time", time_));

        setLayout(layout);
    }
    virtual ~InvalidationEditorWidget() = default;

    virtual void onKeyframeTimeChanged(Keyframe* key, Seconds) override {
        time_->setValue(key->getTime().count());
    }

    Keyframe& getKeyframe() { return keyframe_; }

    virtual void onKeyframeSelectionChanged(Keyframe* key) override {
        setVisible(key->isSelected());
        sequenceEditorWidget_->updateVisibility();
    }

private:
    Keyframe& keyframe_;
    SequenceEditorWidget* sequenceEditorWidget_{nullptr};

    NumberWidget<double>* time_{nullptr};
};

}  // namespace

InvalidationSequenceEditor::InvalidationSequenceEditor(KeyframeSequence& sequence, Track& track,
                                                       AnimationManager& manager, QWidget* parent)
    : SequenceEditorWidget(sequence, track, manager, parent), path_(new QLineEdit()) {

    path_->setToolTip(
        "Invalidate the specified processor / property at each network evaluation."
        "(processorId.propertyId.propertyId, e.g., VolumeRaycaster or "
        "VolumeRaycaster.raycasting.sampleRate)");
    path_->setPlaceholderText("Processor / Property path");

    if (auto* seq = dynamic_cast<InvalidationKeyframeSequence*>(&sequence)) {
        path_->setText(utilqt::toQString(seq->path));
        connect(path_, &QLineEdit::editingFinished, this,
                [this, seq]() { seq->path = utilqt::fromQString(path_->text()); });
    }

    for (size_t i = 0; i < sequence_.size(); i++) {
        onKeyframeAdded(&sequence_[i], &sequence_);
    }

    auto* layout = makeLayout();
    layout->addWidget(makeTitle(track_.getName()));
    layout->addWidget(makeKeyframesWidget());
    layout->addLayout(makeRow(this, "Path", path_));
    setLayout(layout);

    updateVisibility();
}

QWidget* InvalidationSequenceEditor::create(Keyframe* key) {
    return new InvalidationEditorWidget(*key, this);
}

std::string InvalidationSequenceEditor::classIdentifier() {
    return "org.inviwo.animation.InvalidationSequenceEditor";
}

}  // namespace inviwo::animation
