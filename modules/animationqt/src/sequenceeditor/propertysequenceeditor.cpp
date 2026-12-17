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

#include <modules/animationqt/sequenceeditor/propertysequenceeditor.h>

#include <inviwo/core/algorithm/easing.h>
#include <inviwo/core/common/factoryutil.h>
#include <inviwo/core/properties/cameraproperty.h>
#include <inviwo/core/properties/optionproperty.h>
#include <inviwo/core/properties/property.h>
#include <inviwo/core/properties/propertywidgetfactory.h>
#include <inviwo/core/util/logcentral.h>
#include <inviwo/core/util/stringconversion.h>
#include <modules/animation/animationmanager.h>
#include <modules/animation/datastructures/animationtime.h>
#include <modules/animation/datastructures/basekeyframe.h>
#include <modules/animation/datastructures/keyframe.h>
#include <modules/animation/datastructures/keyframeobserver.h>
#include <modules/animation/datastructures/keyframesequence.h>
#include <modules/animation/datastructures/optiontrack.h>
#include <modules/animation/datastructures/propertytrack.h>
#include <modules/animation/datastructures/track.h>
#include <modules/animation/datastructures/valuekeyframesequence.h>
#include <modules/animation/factories/interpolationfactory.h>
#include <modules/animation/factories/interpolationfactoryobject.h>
#include <modules/animation/interpolation/interpolation.h>
#include <modules/animationqt/sequenceeditor/sequenceeditorwidget.h>
#include <modules/qtwidgets/editablelabelqt.h>
#include <modules/qtwidgets/inviwoqtutils.h>
#include <modules/qtwidgets/properties/collapsiblegroupboxwidgetqt.h>
#include <modules/qtwidgets/properties/optionpropertywidgetqt.h>
#include <modules/qtwidgets/properties/propertywidgetqt.h>
#include <modules/qtwidgets/numberwidget.h>

#include <algorithm>
#include <cstddef>
#include <functional>
#include <initializer_list>
#include <memory>
#include <string>
#include <vector>

#include <QComboBox>
#include <QFont>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QSignalBlocker>
#include <QVBoxLayout>
#include <QVariant>
#include <QWidget>

namespace inviwo::animation {

namespace {

class PropertyEditorWidget : public QWidget, public KeyframeObserver {
public:
    PropertyEditorWidget(Keyframe& keyframe, SequenceEditorWidget* parent)
        : QWidget(parent)
        , keyframe_(keyframe)
        , sequenceEditorWidget_(parent)
        , time_(SequenceEditorWidget::makeTime(keyframe_)) {

        auto& propTrack = dynamic_cast<BasePropertyTrack&>(parent->getTrack());

        setObjectName("KeyframeEditorWidget");
        setVisible(keyframe_.isSelected());
        keyframe.addObserver(this);

        const auto space = utilqt::refSpacePx(this);
        setContentsMargins(space, space, space, space);

        property_.reset(propTrack.getProperty()->clone());
        propTrack.setPropertyFromKeyframe(property_.get(), &keyframe);
        property_->onChange([p = property_.get(), &propTrack, k = &keyframe_]() {
            propTrack.setKeyframeFromProperty(p, k);
        });
        property_->setOwner(nullptr);

        if (dynamic_cast<OptionTrack*>(&parent->getTrack())) {
            propertyWidget_ = std::make_unique<OptionPropertyWidgetQt>(
                &dynamic_cast<BaseOptionProperty&>(*property_));
        } else {
            auto propWidget = util::getPropertyWidgetFactory()->create(property_.get());
            propertyWidget_ =
                util::dynamic_unique_ptr_cast<PropertyWidgetQt>(std::move(propWidget));
        }
        if (!propertyWidget_) {
            throw Exception{SourceContext{}, "Failed to create property widget for '{}'",
                            property_->getClassIdentifier()};
        }
        propertyWidget_->setNestedDepth(1);

        if (auto* cameraProperty = dynamic_cast<CameraProperty*>(property_.get())) {
            // HACK: Only show relevant properties for the CameraTrack
            // We should delegate this in case more properties need this
            const std::vector<Property*> properties = cameraProperty->getPropertiesRecursive();
            for (auto* prop : properties) {
                const auto keepProperties = {"lookFrom", "lookTo", "lookUp"};
                if (std::ranges::none_of(keepProperties, [prop](const auto& v) {
                        return v == prop->getIdentifier();
                    })) {
                    prop->setVisible(false);
                }
            }
        }

        auto* layout = new QVBoxLayout();
        PropertyWidgetQt::setSpacingAndMargins(this, layout);
        layout->addLayout(SequenceEditorWidget::makeRow(this, "Time", time_));
        layout->addWidget(propertyWidget_.get());

        // Per-keyframe easing controls
        if (baseKeyframe_ && !dynamic_cast<OptionTrack*>(&parent->getTrack())) {

            easingOut_ = new QComboBox();
            easingIn_ = new QComboBox();

            easingOut_->addItem("None", QVariant::fromValue(std::optional<EasingType>{}));
            easingIn_->addItem("None", QVariant::fromValue(std::optional<EasingType>{}));

            for (size_t i = 0; i < Easing::typeCount; ++i) {
                const auto type = static_cast<EasingType>(i);
                const std::optional<EasingType> typeOpt = type;
                easingOut_->addItem(utilqt::toQString(format_as(type)),
                                    QVariant::fromValue(typeOpt));
                easingIn_->addItem(utilqt::toQString(format_as(type)),
                                   QVariant::fromValue(typeOpt));
            }

            setEasingComboBox(easingOut_, baseKeyframe_->getEaseOut());
            setEasingComboBox(easingIn_, baseKeyframe_->getEaseIn());

            connect(easingOut_, &QComboBox::currentIndexChanged, this, [this](int) {
                const auto easeOut = easingOut_->currentData().value<std::optional<EasingType>>();
                baseKeyframe_->setEaseOut(easeOut);
            });
            connect(easingIn_, &QComboBox::currentIndexChanged, this, [this](int) {
                const auto easeIn = easingIn_->currentData().value<std::optional<EasingType>>();
                baseKeyframe_->setEaseIn(easeIn);
            });

            auto* easingLayout = new QHBoxLayout();
            const auto space = utilqt::refSpacePx(this);
            easingLayout->setContentsMargins(0, 0, 0, 0);
            easingLayout->setSpacing(space);
            easingLayout->addWidget(new QLabel("Ease Out"));
            easingLayout->addWidget(easingOut_);
            easingLayout->addWidget(new QLabel("Ease In"));
            easingLayout->addWidget(easingIn_);
            layout->addLayout(easingLayout);
        }

        setLayout(layout);

        propertyWidget_->initState();
    }

    virtual ~PropertyEditorWidget() = default;

    static void setEasingComboBox(QComboBox* comboBox, std::optional<EasingType> easing) {
        if (easing) {
            comboBox->setCurrentIndex(static_cast<int>(*easing) + 1);
        } else {
            comboBox->setCurrentIndex(0);
        }
    }

    virtual void onKeyframeTimeChanged(Keyframe* key, Seconds) override {
        time_->setValue(key->getTime().count());
        sequenceEditorWidget_->setReorderNeeded();
    }

    Keyframe& getKeyframe() { return keyframe_; }

    virtual void onKeyframeSelectionChanged(Keyframe* key) override {
        setVisible(key->isSelected());
        sequenceEditorWidget_->updateVisibility();
    }

    virtual void onKeyframeEasingChanged(Keyframe*) override {
        if (baseKeyframe_) {
            if (easingOut_) {
                const QSignalBlocker block(easingOut_);
                setEasingComboBox(easingOut_, baseKeyframe_->getEaseOut());
            }
            if (easingIn_) {
                const QSignalBlocker block(easingIn_);
                setEasingComboBox(easingIn_, baseKeyframe_->getEaseIn());
            }
        }
    }

private:
    Keyframe& keyframe_;
    BaseKeyframe* baseKeyframe_{dynamic_cast<BaseKeyframe*>(&keyframe_)};
    SequenceEditorWidget* sequenceEditorWidget_{nullptr};

    std::unique_ptr<Property> property_{nullptr};

    // We need to remove and delete the propertyWidget_ since the destructor of
    // propertyWidget_ tries to use the property. If we do not remove it, it will be
    // destroyed in QWidgets destructor which is called after this destructor, hence, the
    // property has been destroyed.
    std::unique_ptr<PropertyWidgetQt> propertyWidget_{nullptr};

    NumberWidget<double>* time_{nullptr};
    QComboBox* easingOut_{nullptr};
    QComboBox* easingIn_{nullptr};
};

}  // namespace

PropertySequenceEditor::PropertySequenceEditor(KeyframeSequence& sequence, Track& track,
                                               AnimationManager& manager, QWidget* parent)
    : SequenceEditorWidget(sequence, track, manager, parent) {

    auto* layout = makeLayout();
    layout->addWidget(makeTitle(fmt::format("Track: {}", track_.getName())));

    for (size_t i = 0; i < sequence_.size(); i++) {
        onKeyframeAdded(&sequence_[i], &sequence_);
    }
    layout->addWidget(makeKeyframesWidget());

    if (auto* valseq = dynamic_cast<ValueKeyframeSequence*>(&sequence)) {
        interpolation_ = new QComboBox();
        for (auto* interpObj :
             valseq->getSupportedInterpolations(manager.getInterpolationFactory())) {
            auto ip = interpObj->create(nullptr);
            interpolation_->addItem(utilqt::toQString(ip->getDisplayName()),
                                    QVariant(utilqt::toQString(ip->getClassIdentifier())));
            if (valseq->getInterpolation().getClassIdentifier() == ip->getClassIdentifier()) {
                interpolation_->setCurrentIndex(interpolation_->count() - 1);
            }
        }

        connect(interpolation_, &QComboBox::currentIndexChanged, this,
                [this, valseq, &manager](int) {
                    const auto id = utilqt::fromQString(interpolation_->currentData().toString());
                    valseq->setInterpolation(manager.getInterpolationFactory().create(id));
                });

        widgets_ = std::make_unique<CollapsibleGroupBoxWidgetQt>(
            nullptr, &valseq->getInterpolation(), "Settings", false);
        for (auto* prop : valseq->getInterpolation().getProperties()) {
            widgets_->addProperty(prop);
        }

        layout->addLayout(makeRow(this, "Interpolation", interpolation_));
        layout->addWidget(widgets_.get());
    } else if (!dynamic_cast<OptionTrack*>(&track)) {
        delete layout;
        throw Exception{SourceContext{}, "Unsupported property keyframe sequence"};
    }

    setLayout(layout);

    updateVisibility();
}

PropertySequenceEditor::~PropertySequenceEditor() = default;

QWidget* PropertySequenceEditor::create(Keyframe* key) {
    return new PropertyEditorWidget(*key, this);
}

void PropertySequenceEditor::onValueKeyframeSequenceInterpolationDidChange(
    ValueKeyframeSequence* seq) {

    const QSignalBlocker block(interpolation_);
    const auto id = utilqt::toQString(seq->getInterpolation().getClassIdentifier());
    const auto ind = interpolation_->findData(id);
    interpolation_->setCurrentIndex(ind);

    auto widgets = std::make_unique<CollapsibleGroupBoxWidgetQt>(nullptr, &seq->getInterpolation(),
                                                                 "Settings", false);

    layout()->removeWidget(widgets_.get());
    layout()->addWidget(widgets.get());
    for (auto* prop : seq->getInterpolation().getProperties()) {
        widgets->addProperty(prop);
    }

    widgets_ = std::move(widgets);
}

std::string PropertySequenceEditor::classIdentifier() {
    return "org.inviwo.animation.PropertySequenceEditor";
}

}  // namespace inviwo::animation
