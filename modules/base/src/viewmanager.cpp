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

#include <modules/base/viewmanager.h>

#include <inviwo/core/interaction/events/event.h>
#include <inviwo/core/interaction/events/gestureevent.h>
#include <inviwo/core/interaction/events/gesturestate.h>
#include <inviwo/core/interaction/events/interactionevent.h>
#include <inviwo/core/interaction/events/mousebuttons.h>
#include <inviwo/core/interaction/events/mouseevent.h>
#include <inviwo/core/interaction/events/pickingevent.h>
#include <inviwo/core/interaction/events/touchevent.h>
#include <inviwo/core/interaction/events/touchstate.h>
#include <inviwo/core/interaction/events/wheelevent.h>
#include <inviwo/core/interaction/events/contextmenuevent.h>
#include <inviwo/core/util/exception.h>
#include <inviwo/core/util/glmvec.h>
#include <inviwo/core/util/sourcecontext.h>
#include <inviwo/core/util/stdextensions.h>

#include <cstddef>
#include <iterator>
#include <string_view>

#include <flags/flags.h>
#include <glm/vector_relational.hpp>

namespace inviwo {
namespace {

// Positions are normalized using pixel centers 0 through size - 1. A one-pixel
// view has no extent on that axis, including when a splitter is close to an edge.
dvec2 localPosition(const ViewManager::View& view, uvec2 canvas, dvec2 position) {
    const auto pixel = position * (dvec2{canvas} - 1.0) - dvec2{view.pos};
    return {view.size.x > 1 ? pixel.x / (view.size.x - 1) : 0.0,
            view.size.y > 1 ? pixel.y / (view.size.y - 1) : 0.0};
}

}  // namespace

ViewManager::ViewManager() = default;

bool ViewManager::propagatePickingEvent(PickingEvent* pe, Propagator propagator) {

    const auto prop = [&](Event* newEvent, size_t ind) {
        if (newEvent) {
            const auto pressPos = pe->getPressedPosition();
            const auto previousPos = pe->getPreviousPosition();

            const auto localNDC = [&](dvec2 p, double depth) {
                return dvec3{2.0 * localPosition(views_[ind], pe->getCanvasSize(), p) - 1.0, depth};
            };
            const auto pressNDC = localNDC(pressPos, pe->getPressedDepth());
            const auto previousNDC = localNDC(previousPos, pe->getPreviousDepth());

            PickingEvent newPe(pe->getPickingAction(), static_cast<InteractionEvent*>(newEvent),
                               pe->getState(), pe->getPressState(), pe->getPressItem(),
                               pe->getHoverState(), pe->getPressItems(), pe->getGlobalPickingId(),
                               pe->getCurrentGlobalPickingId(), pe->getPressedGlobalPickingId(),
                               pe->getPreviousGlobalPickingId(), pressNDC, previousNDC);

            propagator(&newPe, ind);
            if (newPe.hasBeenUsed()) pe->markAsUsed();
            for (auto* p : newPe.getVisitedProcessors()) pe->markAsVisited(p);
        }
    };

    auto* e = pe->getEvent();
    if (!e) return false;
    bool propagated = false;
    switch (e->hash()) {
        case MouseEvent::chash():
            propagated = propagateMouseEvent(static_cast<MouseEvent*>(e), prop, true);
            break;
        case WheelEvent::chash():
            propagated = propagateWheelEvent(static_cast<WheelEvent*>(e), prop, true);
            break;
        case GestureEvent::chash():
            propagated = propagateGestureEvent(static_cast<GestureEvent*>(e), prop, true);
            break;
        case TouchEvent::chash():
            propagated = propagateTouchEvent(static_cast<TouchEvent*>(e), prop, true);
            break;
        default: propagated = false; break;
    }

    return propagated;
}

bool ViewManager::propagateMouseEvent(MouseEvent* me, Propagator propagator, bool isFromPicking) {
    selectedView_ = eventState_.getView(*this, me);

    if (selectedView_.first && selectedView_.second < views_.size() &&
        !views_[selectedView_.second].empty()) {
        MouseEvent newEvent(*me);
        newEvent.setCanvasSize(uvec2(views_[selectedView_.second].size));
        newEvent.setPosNormalized(
            localPosition(views_[selectedView_.second], me->canvasSize(), me->posNormalized()));
        propagator(&newEvent, selectedView_.second);
        if (newEvent.hasBeenUsed()) me->markAsUsed();
        if (!isFromPicking) {
            for (auto p : newEvent.getVisitedProcessors()) me->markAsVisited(p);
        }

        return true;
    } else {
        return false;
    }
}

bool ViewManager::propagateWheelEvent(WheelEvent* we, Propagator propagator, bool isFromPicking) {
    selectedView_ = findView(we->pos());

    if (selectedView_.first && selectedView_.second < views_.size() &&
        !views_[selectedView_.second].empty()) {
        WheelEvent newEvent(*we);
        newEvent.setCanvasSize(uvec2(views_[selectedView_.second].size));
        newEvent.setPosNormalized(
            localPosition(views_[selectedView_.second], we->canvasSize(), we->posNormalized()));
        propagator(&newEvent, selectedView_.second);
        if (newEvent.hasBeenUsed()) we->markAsUsed();
        if (!isFromPicking) {
            for (auto p : newEvent.getVisitedProcessors()) we->markAsVisited(p);
        }
        return true;
    } else {
        return false;
    }
}

bool ViewManager::propagateGestureEvent(GestureEvent* ge, Propagator propagator,
                                        bool isFromPicking) {
    selectedView_ = eventState_.getView(*this, ge);

    if (selectedView_.first && selectedView_.second < views_.size() &&
        !views_[selectedView_.second].empty()) {
        GestureEvent newEvent(*ge);
        newEvent.setCanvasSize(uvec2(views_[selectedView_.second].size));
        newEvent.setScreenPosNormalized(localPosition(views_[selectedView_.second],
                                                      ge->canvasSize(), ge->screenPosNormalized()));
        propagator(&newEvent, selectedView_.second);
        if (newEvent.hasBeenUsed()) ge->markAsUsed();
        if (!isFromPicking) {
            for (auto p : newEvent.getVisitedProcessors()) ge->markAsVisited(p);
        }
        return true;
    } else {
        return false;
    }
}

bool ViewManager::propagateTouchEvent(TouchEvent* te, Propagator propagator, bool isFromPicking) {
    auto& touchPoints = te->touchPoints();

    std::unordered_map<size_t, std::vector<TouchPoint>> viewIdToTouchPoints;
    std::vector<int> usedPointIds;
    size_t routed = 0;

    auto idToView = eventState_.getView(*this, te);
    for (const auto& point : touchPoints) {
        const auto it = idToView.find(point.id());
        if (it != idToView.end()) {
            viewIdToTouchPoints[it->second].push_back(point);
        }
    }

    for (const auto& item : viewIdToTouchPoints) {
        const auto& viewId = item.first;
        auto points = item.second;

        if (viewId >= views_.size() || views_[viewId].empty()) continue;
        const auto& view = views_[viewId];
        routed += points.size();
        for (auto& p : points) {
            p.setCanvasSize(uvec2(view.size));
            p.setPosNormalized(localPosition(view, te->canvasSize(), p.posNormalized()));
            p.setPrevPosNormalized(localPosition(view, te->canvasSize(), p.prevPosNormalized()));
            p.setPressedPosNormalized(
                localPosition(view, te->canvasSize(), p.pressedPosNormalized()));
        }

        TouchEvent newEvent(points, te->getDevice(), te->modifiers());

        propagator(&newEvent, viewId);

        if (!isFromPicking) {
            for (auto p : newEvent.getVisitedProcessors()) te->markAsVisited(p);
        }
        if (newEvent.hasBeenUsed()) {
            for (const auto& p : points) {
                usedPointIds.push_back(p.id());
            }
        }
    }

    // A view can receive a touch without consuming it. In that case the
    // layout must not broadcast the same touch to every other input.
    const bool allRouted = routed == touchPoints.size();
    std::erase_if(touchPoints, [&](const auto& p) { return util::contains(usedPointIds, p.id()); });

    if (touchPoints.empty()) {
        te->markAsUsed();
    }

    return allRouted;
}

bool ViewManager::propagateEvent(Event* event, Propagator propagator) {
    switch (event->hash()) {
        case PickingEvent::chash(): {
            return propagatePickingEvent(static_cast<PickingEvent*>(event), propagator);
        }
        case MouseEvent::chash(): {
            return propagateMouseEvent(static_cast<MouseEvent*>(event), propagator, false);
        }
        case WheelEvent::chash(): {
            return propagateWheelEvent(static_cast<WheelEvent*>(event), propagator, false);
        }
        case GestureEvent::chash(): {
            return propagateGestureEvent(static_cast<GestureEvent*>(event), propagator, false);
        }
        case TouchEvent::chash(): {
            return propagateTouchEvent(static_cast<TouchEvent*>(event), propagator, false);
        }
        default: return false;
    }
}

std::pair<bool, ViewManager::ViewId> ViewManager::getSelectedView() const { return selectedView_; }

const ViewManager::ViewList& ViewManager::getViews() const { return views_; }

void ViewManager::push_back(View view) { views_.push_back(view); }

void ViewManager::erase(View view) {
    std::erase_if(views_, [&](const auto& v) { return view.pos == v.pos && view.size == v.size; });
}

void ViewManager::erase(ViewId ind) {
    if (ind < views_.size()) {
        views_.erase(views_.begin() + ind);
    }
}

void ViewManager::replace(ViewId ind, View view) {
    if (ind < views_.size()) {
        views_[ind] = view;
    } else {
        throw Exception("Out of range");
    }
}

ViewManager::View& ViewManager::operator[](ViewId ind) { return views_[ind]; }
const ViewManager::View& ViewManager::operator[](ViewId ind) const { return views_[ind]; }

size_t ViewManager::size() const { return views_.size(); }

void ViewManager::clear() { views_.clear(); }

std::pair<bool, ViewManager::ViewId> ViewManager::findView(ivec2 pos) const {
    const auto it = util::find_if(views_, [&](const auto& view) { return inView(view, pos); });
    if (it != views_.end()) {
        return {true, std::distance(views_.begin(), it)};
    } else {
        return {false, 0};
    }
}

bool ViewManager::inView(const View& view, const ivec2& pos) {
    return glm::all(glm::greaterThanEqual(pos, view.pos)) &&
           glm::all(glm::lessThan(pos, view.pos + view.size));
}

std::pair<bool, ViewManager::ViewId> ViewManager::EventState::getView(ViewManager& m,
                                                                      const MouseEvent* me) {
    if (!pressing_ && me->buttonState() != MouseButton::None) {  // Start Pressing
        pressing_ = true;
        pressedView_ = m.findView(static_cast<ivec2>(me->pos()));
    } else if (pressing_ && me->buttonState() == MouseButton::None) {  // Stop Pressing
        pressing_ = false;
        const auto released = pressedView_;
        pressedView_ = {false, 0};
        if (me->state() == MouseState::Release) return released;
    }
    return pressing_ ? pressedView_ : m.findView(static_cast<ivec2>(me->pos()));
}

std::pair<bool, ViewManager::ViewId> ViewManager::EventState::getView(ViewManager& m,
                                                                      const GestureEvent* ge) {
    if (ge->state() == GestureState::Started) {
        const auto extent = dvec2{ge->canvasSize()} - 1.0;
        gestureView_ = m.findView(ivec2{extent * ge->screenPosNormalized()});
    } else if (ge->state() == GestureState::Finished || ge->state() == GestureState::Canceled) {
        const auto released = gestureView_;
        gestureView_ = {false, 0};
        return released;
    }
    return gestureView_;
}

std::unordered_map<int, ViewManager::ViewId> ViewManager::EventState::getView(
    ViewManager& m, const TouchEvent* te) {

    std::unordered_map<int, ViewId> newTouchpointIdToViewID;

    for (const auto& tp : te->touchPoints()) {
        switch (tp.state()) {
            case TouchState::Started: {
                const auto res = m.findView(static_cast<ivec2>(tp.pos()));
                if (res.first) {
                    touchpointIdToViewId_[tp.id()] = res.second;
                    newTouchpointIdToViewID[tp.id()] = res.second;
                }
                break;
            }
            case TouchState::Finished: {
                const auto it = touchpointIdToViewId_.find(tp.id());
                if (it != touchpointIdToViewId_.end()) {
                    newTouchpointIdToViewID[tp.id()] = it->second;
                }
                touchpointIdToViewId_.erase(tp.id());
                break;
            }
            case TouchState::Stationary:
            case TouchState::Updated:
            case TouchState::None:
            default:                     {
                const auto it = touchpointIdToViewId_.find(tp.id());
                if (it != touchpointIdToViewId_.end()) {
                    newTouchpointIdToViewID[tp.id()] = it->second;
                }
                break;
            }
        }
    }
    return newTouchpointIdToViewID;
}

}  // namespace inviwo
