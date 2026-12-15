/*********************************************************************************
 *
 * Inviwo - Interactive Visualization Workshop
 *
 * Copyright (c) 2017-2026 Inviwo Foundation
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

#include <modules/animationqt/sequenceeditor/sequenceeditorwidget.h>

#include <modules/animation/datastructures/keyframe.h>  // IWYU pragma: keep
#include <modules/animation/datastructures/keyframesequence.h>

#include <modules/qtwidgets/properties/propertywidgetqt.h>
#include <modules/qtwidgets/inviwoqtutils.h>

#include <algorithm>
#include <utility>
#include <vector>

#include <QVBoxLayout>
#include <QLabel>

namespace inviwo::animation {

class AnimationManager;
class Track;

SequenceEditorWidget::SequenceEditorWidget(KeyframeSequence& sequence, Track& track,
                                           AnimationManager&, QWidget* parent)
    : QWidget(parent), sequence_(sequence), track_{track}, keyframesLayout_{new QVBoxLayout()} {
    setObjectName("SequenceEditorWidget");

    sequence_.addObserver(this);
    setContentsMargins(0, 0, 0, 0);

    const auto space = utilqt::refSpacePx(this);
    keyframesLayout_->setContentsMargins(0, 0, 0, 0);
    keyframesLayout_->setSpacing(space);
}

void SequenceEditorWidget::updateVisibility() {
    setVisible(sequence_.isSelected() || sequence_.isAnyKeyframeSelected());
}

void SequenceEditorWidget::onKeyframeSequenceSelectionChanged(KeyframeSequence*) {
    updateVisibility();
}

void SequenceEditorWidget::onKeyframeAdded(Keyframe* key, KeyframeSequence*) {
    if (auto* w = create(key)) {
        keyframesLayout_->addWidget(w);
        keyframeEditorWidgets_[key] = w;
        setReorderNeeded();
    }
}

void SequenceEditorWidget::onKeyframeRemoved(Keyframe* key, KeyframeSequence*) {
    const auto it = keyframeEditorWidgets_.find(key);
    if (it != keyframeEditorWidgets_.end()) {
        keyframesLayout_->removeWidget(it->second);
        delete it->second;
        keyframeEditorWidgets_.erase(it);
        setReorderNeeded();
    }
}

void SequenceEditorWidget::setReorderNeeded() { reorderNeeded_ = true; }

void SequenceEditorWidget::reorderKeyframes() {
    std::vector<std::pair<const Keyframe*, QWidget*>> widgets(keyframeEditorWidgets_.begin(),
                                                              keyframeEditorWidgets_.end());

    std::ranges::stable_sort(widgets, [](auto& a, auto& b) {
        return a.first->getTime().count() < b.first->getTime().count();
    });

    bool orderChanged = false;
    int i = 0;
    for (const auto w : widgets) {
        orderChanged |= keyframesLayout_->indexOf(w.second) != i++;
    }

    if (orderChanged) {
        for (const auto w : widgets) {
            keyframesLayout_->removeWidget(w.second);
        }
        for (const auto w : widgets) {
            keyframesLayout_->addWidget(w.second);
        }
    };
}

void SequenceEditorWidget::paintEvent(QPaintEvent* event) {
    if (reorderNeeded_) {
        reorderKeyframes();
        reorderNeeded_ = false;
    }

    QWidget::paintEvent(event);
}

QLabel* SequenceEditorWidget::makeLabel(std::string_view text) {
    auto* label = new QLabel(utilqt::toQString(text));
    PropertyWidgetQt::setHorizontalStretch(label, 1);
    return label;
}

QWidget* SequenceEditorWidget::makeTitle(std::string_view text) {
    auto* label = new QLabel(utilqt::toQString(text));
    auto font = label->font();
    font.setBold(true);
    label->setFont(font);
    return label;
}

QHBoxLayout* SequenceEditorWidget::makeRow(QWidget* ref, std::string_view label, QWidget* widget) {
    auto* layout = new QHBoxLayout();

    const auto space = utilqt::refSpacePx(ref);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(space);

    layout->addWidget(SequenceEditorWidget::makeLabel(label));
    PropertyWidgetQt::setHorizontalStretch(widget, 3);
    layout->addWidget(widget);
    return layout;
}

QVBoxLayout* SequenceEditorWidget::makeLayout() {
    auto* layout = new QVBoxLayout();
    const auto space = utilqt::refSpacePx(this);
    layout->setContentsMargins(space * 2, space, space, space);
    layout->setSpacing(space);
    return layout;
}

NumberWidget<double>* SequenceEditorWidget::makeTime(Keyframe& keyframe) {
    auto* time = new NumberWidget<double>{NumberWidgetConfig{
        .interaction = NumberWidgetConfig::Interaction::Dragging, .barVisible = false}};

    time->setValue(keyframe.getTime().count());
    time->setIncrement(0.01);
    time->setMinValue(0.0, ConstraintBehavior::Immutable);
    time->setMaxValue(std::numeric_limits<double>::max(), ConstraintBehavior::Ignore);
    time->setToolTip("Time [s]");
    time->setPostfix("s");

    connect(time, &NumberWidget<double>::valueChanged,
            [time, &keyframe]() { keyframe.setTime(Seconds{time->getValue()}); });
    connect(time, &NumberWidget<double>::editingFinished,
            [time, &keyframe]() { keyframe.setTime(Seconds{time->getValue()}); });

    return time;
}

QWidget* SequenceEditorWidget::makeKeyframesWidget() {
    auto* widget = new QWidget();
    widget->setLayout(keyframesLayout_);
    widget->setObjectName("KeyframeEditorWidgets");
    return widget;
}

}  // namespace inviwo::animation
