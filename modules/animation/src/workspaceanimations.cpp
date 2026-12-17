/*********************************************************************************
 *
 * Inviwo - Interactive Visualization Workshop
 *
 * Copyright (c) 2021-2026 Inviwo Foundation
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

#include <modules/animation/workspaceanimations.h>

#include <inviwo/core/common/inviwoapplication.h>
#include <inviwo/core/io/serialization/deserializer.h>
#include <inviwo/core/io/serialization/serializer.h>
#include <inviwo/core/network/processornetwork.h>
#include <inviwo/core/network/workspacemanager.h>
#include <inviwo/core/util/exception.h>
#include <inviwo/core/util/typetraits.h>
#include <modules/animation/datastructures/animation.h>
#include <modules/animation/datastructures/animationobserver.h>
#include <modules/animation/datastructures/animationtime.h>
#include <modules/animation/datastructures/keyframe.h>
#include <modules/animation/datastructures/keyframesequence.h>
#include <modules/animation/datastructures/track.h>
#include <modules/animation/mainanimation.h>

#include <algorithm>
#include <functional>
#include <iterator>
#include <string>
#include <utility>

namespace inviwo::animation {
class AnimationController;
class AnimationManager;

WorkspaceAnimations::WorkspaceAnimations(InviwoApplication* app, AnimationManager& animationManager,
                                         AnimationModule& module)
    : animationManager_{animationManager}
    , animations_{[&]() {
        std::vector<std::unique_ptr<Animation>> res;
        res.push_back(std::make_unique<Animation>(&animationManager_, "Animation 1"));
        return res;
    }()}
    , mainAnimation_(app, *animations_.front(), module)
    , app_{app} {

    animationClearHandle_ = app->getWorkspaceManager()->onClear([&]() { clear(); });
    animationSerializationHandle_ = app->getWorkspaceManager()->onSave([&](Serializer& s) {
        s.serialize("AnimationMetaData", metaData_, "MetaData");
        s.serialize("MainAnimationIndex", getMainAnimationIndex());
        s.serialize("Animations", animations_, "Animation");
    });
    animationDeserializationHandle_ = app->getWorkspaceManager()->onLoad([&](Deserializer& d) {
        d.deserialize("AnimationMetaData", metaData_, "MetaData");

        size_t mainAnimation = 0;
        d.deserialize("MainAnimationIndex", mainAnimation);

        d.deserialize("Animations", animations_, "Animation",
                      deserializer::IndexFunctions{
                          .makeNew =
                              [&]() {
                                  // Must pass AnimationManager to Animation constructor
                                  return std::make_unique<Animation>(&animationManager_);
                              },
                          .onNew = [&](std::unique_ptr<Animation>&,
                                       size_t) { addInternal(--animations_.end()); },
                          .onRemove =
                              [&](std::unique_ptr<Animation>& anim, size_t) {
                                  // Previously last element was removed
                                  onChanged.invoke(size(), *anim);
                              }});

        // Failsafe in case no animation was found
        if (animations_.empty()) {
            add("Animation 1");
        }
        setMainAnimation(*animations_[std::min(mainAnimation, size() - 1)]);
    });

    onChanged.add([app = app_](size_t, Animation&) { app->getWorkspaceManager()->setModified(); });
}

WorkspaceAnimations::~WorkspaceAnimations() = default;

Animation& animation::WorkspaceAnimations::get(size_t index) { return *animations_.at(index); }

std::vector<Animation*> WorkspaceAnimations::get(std::string_view name) {
    std::vector<Animation*> animations;
    for (auto& elem : animations_) {
        if (elem->getName() == name) {
            animations.push_back(elem.get());
        }
    }
    return animations;
}

Animation& WorkspaceAnimations::operator[](size_t i) { return *animations_[i]; }

const Animation& WorkspaceAnimations::operator[](size_t i) const { return *animations_[i]; }

WorkspaceAnimations::const_iterator WorkspaceAnimations::begin() const {
    return util::makeIndirectIterator(animations_.begin());
}

WorkspaceAnimations::const_iterator WorkspaceAnimations::end() const {
    return util::makeIndirectIterator(animations_.end());
}

WorkspaceAnimations::iterator WorkspaceAnimations::begin() {
    return util::makeIndirectIterator(animations_.begin());
}

WorkspaceAnimations::iterator WorkspaceAnimations::end() {
    return util::makeIndirectIterator(animations_.end());
}

Animation& WorkspaceAnimations::add(std::string_view name) {
    return add(Animation(&animationManager_, name));
}

Animation& WorkspaceAnimations::add(Animation anim) {
    animations_.emplace_back(std::make_unique<Animation>(std::move(anim)));
    addInternal(--animations_.end());
    return *animations_.back();
}

void WorkspaceAnimations::addInternal(std::vector<std::unique_ptr<Animation>>::iterator aniIt) {
    (*aniIt)->AnimationObservable::addObserver(this);
    for (auto& track : **aniIt) {
        for (size_t seqi = 0; seqi < track.size(); seqi++) {
            for (size_t keyi = 0; keyi < track[seqi].size(); keyi++) {
                track[seqi][keyi].addObserver(this);
            }
            track[seqi].addObserver(this);
        }
        track.addObserver(this);
    }

    onChanged.invoke(std::distance(animations_.begin(), aniIt), **aniIt);
}

Animation& WorkspaceAnimations::insert(size_t index, std::string_view name) {
    return insert(begin() + index, name);
}

Animation& WorkspaceAnimations::insert(const_iterator position, std::string_view name) {
    const auto newIt =
        animations_.insert(position.base(), std::make_unique<Animation>(&animationManager_, name));
    addInternal(newIt);
    return **newIt;
}

void WorkspaceAnimations::erase(size_t index) { erase(begin() + index); }

void WorkspaceAnimations::erase(const_iterator position) {
    // First ensure that the MainAnimation is valid
    if (size() == 1) {
        animations_[0]->clear();
        animations_[0]->setName("Animation 1");
        onChanged.invoke(0, *animations_[0]);
        return;
    }
    // Upgrade iter
    const auto pos = animations_.begin() + std::distance(animations_.cbegin(), position.base());

    if (size() > 1 && find(&mainAnimation_.get()).base() == pos) {
        // The selected one will be removed, select next after
        const auto newMain = pos == animations_.begin() ? pos + 1 : pos - 1;
        mainAnimation_.set(**newMain);
    }
    auto anim = std::move(*pos); // Keep the animation alive until after the onChange call. 
    const auto oldIndex = std::distance(animations_.begin(), pos);
    animations_.erase(pos);

    onChanged.invoke(oldIndex, *anim);
}

void WorkspaceAnimations::clear() {
    const auto nAnimations = static_cast<int>(size()) - 1;
    for (auto i = nAnimations; i >= 0; i--) {
        erase(i);
    }
}

void WorkspaceAnimations::setMainAnimation(Animation& anim) {
    if (const auto it = find(&anim); it != end()) {
        mainAnimation_.set(anim);
    } else {
        add(anim);
        mainAnimation_.set(*animations_.back());
    }
}

size_t WorkspaceAnimations::getMainAnimationIndex() const {
    const auto it = find(&mainAnimation_.get());
    return std::distance(begin(), it);
}

MainAnimation& WorkspaceAnimations::getMainAnimation() { return mainAnimation_; }

const MainAnimation& WorkspaceAnimations::getMainAnimation() const { return mainAnimation_; }

WorkspaceAnimations::const_iterator WorkspaceAnimations::find(const Animation* anim) const {
    return std::find_if(begin(), end(), [anim](const auto& a) { return anim == &a; });
}

WorkspaceAnimations::iterator WorkspaceAnimations::find(const Animation* anim) {
    return std::find_if(begin(), end(), [anim](const auto& a) { return anim == &a; });
}

void WorkspaceAnimations::removeMetaData(std::string_view key) {
    if (const auto it = metaData_.find(key); it != metaData_.end()) {
        metaData_.erase(it);
    }
}

void WorkspaceAnimations::onAnyChange() { app_->getWorkspaceManager()->setModified(); }

void WorkspaceAnimations::onAnimationChanged(AnimationController*, Animation*, Animation* newAnim) {
    if (find(newAnim) == end()) {
        // WorkspaceAnimations must own the Animation
        throw Exception("MainAnimation must be set through WorkspaceAnimations");
    }

    onAnyChange();
}

void WorkspaceAnimations::onTrackAdded(Track* track) {
    track->addObserver(this);
    onAnyChange();
}
void WorkspaceAnimations::onTrackRemoved(Track* track) {
    track->removeObserver(this);
    onAnyChange();
}
void WorkspaceAnimations::onNameChanged(Animation*) { onAnyChange(); }
void WorkspaceAnimations::onKeyframeSequenceAdded(Track*, KeyframeSequence* seq) {
    seq->addObserver(this);
    onAnyChange();
}
void WorkspaceAnimations::onKeyframeSequenceRemoved(Track*, KeyframeSequence* seq) {
    seq->removeObserver(this);
    onAnyChange();
}
void WorkspaceAnimations::onEnabledChanged(Track*) { onAnyChange(); }
void WorkspaceAnimations::onNameChanged(Track*) { onAnyChange(); }
void WorkspaceAnimations::onPriorityChanged(Track*) { onAnyChange(); }
void WorkspaceAnimations::onKeyframeAdded(Keyframe* key, KeyframeSequence*) {
    key->addObserver(this);
    onAnyChange();
}
void WorkspaceAnimations::onKeyframeRemoved(Keyframe* key, KeyframeSequence*) {
    key->removeObserver(this);
    onAnyChange();
}
void WorkspaceAnimations::onKeyframeSequenceMoved(KeyframeSequence*) { onAnyChange(); }
void WorkspaceAnimations::onKeyframeSequenceSelectionChanged(KeyframeSequence*) { onAnyChange(); }
void WorkspaceAnimations::onKeyframeTimeChanged(Keyframe*, Seconds) { onAnyChange(); }
void WorkspaceAnimations::onKeyframeSelectionChanged(Keyframe*) { onAnyChange(); }

}  // namespace inviwo::animation
