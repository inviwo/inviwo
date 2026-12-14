/*********************************************************************************
 *
 * Inviwo - Interactive Visualization Workshop
 *
 * Copyright (c) 2014-2026 Inviwo Foundation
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

#include <modules/base/processors/imageoverlaybase.h>

#include <inviwo/core/interaction/events/event.h>
#include <inviwo/core/interaction/events/resizeevent.h>
#include <inviwo/core/interaction/events/touchevent.h>
#include <inviwo/core/properties/property.h>
#include <inviwo/core/util/raiiutils.h>
#include <inviwo/core/util/rendercontext.h>

#include <utility>

namespace inviwo {

ImageOverlayProperty::ImageOverlayProperty(std::string identifier, std::string displayName,
                                           InvalidationLevel invalidationLevel,
                                           PropertySemantics semantics)
    : CompositeProperty(identifier, displayName, invalidationLevel, semantics)
    , pos_("position", "Position", vec2(0.25f), vec2(0.0f), vec2(1.0f), vec2(0.01f),
           InvalidationLevel::Valid)
    , size_("size", "Size",
            util::ordinalLength(vec2(0.48f), vec2(1.0f))
                .set(InvalidationLevel::Valid)
                .set("Size of the overlay image."_help))
    , absolutePos_("absolutePos", "Position (absolute)",
                   util::ordinalCount(ivec2(10), ivec2(2048))
                       .setMin(ivec2(1))
                       .set(InvalidationLevel::Valid)
                       .set("Position of the overlay image."_help))
    , absoluteSize_(
          "absoluteSize", "Size (absolute)",
          util::ordinalCount(ivec2(10), ivec2(2048)).setMin(ivec2(1)).set(InvalidationLevel::Valid))
    , anchorPos_("anchor", "Anchor",
                 util::ordinalSymmetricVector(vec2(0.0f), vec2(1.0f))
                     .set("Anchor of the overlay image for alignment."_help)
                     .set(InvalidationLevel::Valid))
    , blendMode_("blendMode", "Blending Mode", "Blend mode used for mixing the overlay image."_help,
                 {{"replace", "Replace", BlendMode::Replace}, {"over", "Blend", BlendMode::Over}},
                 1, InvalidationLevel::InvalidResources)
    , positioningMode_("positioningMode", "Positioning Mode",
                       {{"absolute", "Absolute", Positioning::Absolute},
                        {"relative", "Relative", Positioning::Relative}},
                       1, InvalidationLevel::Valid)
    , sizeMode_("sizeMode", "Size Mode",
                {{"absolute", "Absolute", Positioning::Absolute},
                 {"relative", "Relative", Positioning::Relative}},
                1, InvalidationLevel::Valid)
    , viewDimensions_(-1, -1)
    , viewport_(0, 0, 1, 1)
    , isDeserializing_(false) {

    const auto updateCallback = [&]() { updateViewport(); };

    positioningMode_.onChange([&]() {
        pos_.setVisible(positioningMode_.get() == Positioning::Relative);
        absolutePos_.setVisible(positioningMode_.get() == Positioning::Absolute);
        updateViewport();
    });
    pos_.onChange(updateCallback);
    absolutePos_.onChange(updateCallback);
    sizeMode_.onChange([&]() {
        size_.setVisible(sizeMode_.get() == Positioning::Relative);
        absoluteSize_.setVisible(sizeMode_.get() == Positioning::Absolute);
        updateViewport();
    });
    size_.onChange(updateCallback);
    absoluteSize_.onChange(updateCallback);
    anchorPos_.onChange(updateCallback);
    blendMode_.onChange(updateCallback);

    addProperty(positioningMode_);
    addProperty(pos_);
    addProperty(absolutePos_);

    addProperty(sizeMode_);
    addProperty(size_);
    addProperty(absoluteSize_);

    addProperty(anchorPos_);
    addProperty(blendMode_);

    updateVisibilityState();
}

void ImageOverlayProperty::setViewDimensions(ivec2 viewDim) {
    viewDimensions_ = viewDim;
    updateViewport();
}

const ivec4& ImageOverlayProperty::getViewport() const { return viewport_; }

auto ImageOverlayProperty::getBlendMode() const -> BlendMode { return blendMode_; }

void ImageOverlayProperty::deserialize(Deserializer& d) {
    {
        const util::KeepTrueWhileInScope guard{&isDeserializing_};
        CompositeProperty::deserialize(d);
    }
    updateVisibilityState();
    if (viewDimensions_.x > 0 && viewDimensions_.y > 0) updateViewport();
}

void ImageOverlayProperty::updateViewport() {
    if (isDeserializing_) return;

    const vec2 viewDim(viewDimensions_);

    vec2 pos = positioningMode_.get() == Positioning::Absolute ? vec2{absolutePos_.get()}
                                                               : pos_.get() * viewDim;
    const auto size = sizeMode_.get() == Positioning::Absolute ? vec2{absoluteSize_.get()}
                                                               : size_.get() * viewDim;

    // consider anchor position
    const vec2 shift = 0.5f * size * (anchorPos_.get() + vec2(1.0f, 1.0f));
    pos.x -= shift.x;
    // negate y axis
    pos.y = viewDim.y - (pos.y + shift.y);

    // use pixel aligned positions for best results
    viewport_ = ivec4(pos.x, pos.y, size.x, size.y);
    // mark the composite property as modified. This will in turn trigger a
    // resize event in ImageOverlayBase::onStatusChange().
    CompositeProperty::propertyModified();
    // If an ImagePort with a non-resizeable image is connected, there
    // will be no change in the inport and the ImageOverlay processor
    // is not re-evaluated.
    // Thus we need to invalidate the property as well.
    CompositeProperty::invalidate(InvalidationLevel::InvalidOutput, this);
}

void ImageOverlayProperty::updateVisibilityState() {
    size_.setVisible(sizeMode_.get() == Positioning::Relative);
    absoluteSize_.setVisible(sizeMode_.get() == Positioning::Absolute);

    pos_.setVisible(positioningMode_.get() == Positioning::Relative);
    absolutePos_.setVisible(positioningMode_.get() == Positioning::Absolute);
}

ImageOverlayBase::ImageOverlayBase(std::unique_ptr<ImageOverlayProperty> property,
                                   OutportDeterminesSize inputSize)
    : inport_("inport", "Source image."_help, inputSize)
    , overlayPort_("overlay", "Overlay image."_help, inputSize)
    , outport_("outport", "The output image."_help)
    , enabled_("enabled", "Overlay Enabled", true)
    , overlayInteraction_("overlayInteraction", "Overlay Interaction",
                          "Allow interactions on overlay images."_help, false)
    , passThroughEvent_("passTroughEvent", "Pass Events on to Main View",
                        "Events unhandled by the overlay will be passed"_help, false)
    , overlayProperty_(std::move(property))
    , border_("border", "Border", true)
    , borderColor_("borderColor", "Color", vec4(0.0f, 0.0f, 0.0f, 1.0f), vec4(0.0f), vec4(1.0f))
    , borderWidth_("borderWidth", "Width", 2, 0, 100) {
    overlayPort_.setOptional(true);
    addPorts(inport_, overlayPort_, outport_);
    viewManager_.push_back(overlayProperty_->getViewport());
    overlayPort_.onConnect([this]() { onStatusChange(true); });
    addProperties(enabled_, overlayInteraction_, passThroughEvent_, *overlayProperty_);
    borderColor_.setSemantics(PropertySemantics::Color);
    border_.addProperties(borderColor_, borderWidth_);
    addProperty(border_);
    enabled_.onChange([this]() {
        // Bypass can expose a fixed-size source. Restore the last canvas request
        // when drawing resumes without resizing that shared image.
        if (enabled_ && !outport_.hasEditableData() &&
            glm::all(glm::greaterThan(currentDim_, ivec2{0}))) {
            outport_.setDimensions(size2_t{currentDim_});
        }
    });
    overlayProperty_->onChange([this]() { onStatusChange(); });
}

void ImageOverlayBase::propagateEvent(Event* event, Outport* source) {
    if (!event->markAsVisited(this)) return;
    invokeEvent(event);
    if (event->hasBeenUsed()) return;

    if (const auto* resize = event->getAs<ResizeEvent>()) {
        // A canvas replays its size on connection changes. Even an unchanged
        // inset must forward that request to newly connected processors.
        updateViewports(resize->size(), true);
        inport_.propagateEvent(event);
        return;
    }
    if (enabled_ && overlayInteraction_ && overlayPort_.isConnected() && overlayPort_.isReady()) {
        const auto inside = viewManager_.propagateEvent(event, [&](Event* local, size_t) {
            overlayPort_.propagateEvent(local);
            // A touch event can contain fingers in both views. Keep the main
            // view's points and remove the ones owned by the overlay.
            if (!passThroughEvent_ && local->getAs<TouchEvent>()) local->markAsUsed();
        });
        if ((inside && !passThroughEvent_) || event->hasBeenUsed()) return;
    }
    if (event->shouldPropagateTo(&inport_, this, source)) inport_.propagateEvent(event);
}

void ImageOverlayBase::onStatusChange(bool forceResize) {
    const auto previousSize = viewManager_[0].size;
    viewManager_.replace(0, overlayProperty_->getViewport());
    if (overlayPort_.isConnected() && (forceResize || previousSize != viewManager_[0].size)) {
        rendercontext::activateDefault();
        const auto& view = viewManager_[0];
        ResizeEvent e{view.empty() ? size2_t{1} : size2_t{view.size}};
        overlayPort_.propagateEvent(&e);
    }
}

void ImageOverlayBase::updateViewports(ivec2 dim, bool force) {
    if (currentDim_ != dim) {
        // Send one size request below instead of another from the property callback.
        const Property::OnChangeBlocker block{*overlayProperty_};
        currentDim_ = dim;
        overlayProperty_->setViewDimensions(dim);
    } else if (!force) {
        return;
    }
    onStatusChange(force);
}

}  // namespace inviwo
