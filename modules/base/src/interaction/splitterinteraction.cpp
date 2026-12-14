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

#include <modules/base/interaction/splitterinteraction.h>

#include <inviwo/core/interaction/events/mousebuttons.h>
#include <inviwo/core/interaction/events/mousecursors.h>
#include <inviwo/core/interaction/events/mouseevent.h>
#include <inviwo/core/interaction/events/pickingevent.h>
#include <inviwo/core/interaction/events/touchevent.h>
#include <inviwo/core/interaction/events/touchstate.h>
#include <inviwo/core/interaction/pickingmapper.h>
#include <inviwo/core/interaction/pickingstate.h>

#include <utility>

namespace inviwo {

SplitterInteraction::SplitterInteraction(Processor* processor)
    : pickingMapper_{processor, 1, [this](PickingEvent* e) { handlePickingEvent(e); }} {}

void SplitterInteraction::configure(splitter::Direction direction, size_t count) {
    currentDirection_ = direction;
    if (pickingMapper_.getSize() < count) pickingMapper_.resize(count);
    if (std::cmp_greater_equal(hoveredSplitter_, count)) hoveredSplitter_ = -1;
    pickingMapper_.setEnabled(count != 0);
}

void SplitterInteraction::setInvalidateAction(InvalidateCallback callback) {
    invalidate_ = std::move(callback);
}

void SplitterInteraction::setDragAction(DragCallback callback) {
    dragAction_ = std::move(callback);
}

void SplitterInteraction::handlePickingEvent(PickingEvent* e) {
    bool triggerUpdate = false;
    const int pickId = static_cast<int>(e->getPickedId());

    const auto moveAction = [&](dvec2 screenPos) {
        if (!dragAction_) return;

        // screenPos in normalized screen coords [0,1]
        if (currentDirection_ == splitter::Direction::Vertical) {
            dragAction_(static_cast<float>(screenPos.x), pickId);
        } else {
            // invert vertical position
            screenPos.y = 1.0 - screenPos.y;
            dragAction_(static_cast<float>(screenPos.y), pickId);
        }
    };

    if (auto mouseEvent = e->getEventAs<MouseEvent>()) {
        const bool leftMouseBtn = (mouseEvent->button() == MouseButton::Left);
        const bool mousePress = (mouseEvent->state() == MouseState::Press);
        const bool mouseMove = (mouseEvent->state() == MouseState::Move);

        if (e->getState() == PickingState::Started) {
            hoveredSplitter_ = pickId;

            const auto cursor = (currentDirection_ == splitter::Direction::Vertical)
                                    ? MouseCursor::SplitH
                                    : MouseCursor::SplitV;
            mouseEvent->setMouseCursor(cursor);
            triggerUpdate = true;
        } else if (e->getState() == PickingState::Finished) {
            // end hover
            hoveredSplitter_ = -1;
            mouseEvent->setMouseCursor(MouseCursor::Arrow);
            triggerUpdate = true;
        } else if (e->getState() == PickingState::Updated) {
            if (mouseMove && (mouseEvent->buttonState() & MouseButton::Left) == MouseButton::Left) {
                moveAction(e->getPosition());
                triggerUpdate = true;
                e->markAsUsed();
            } else if (leftMouseBtn) {
                if (mousePress) {
                    triggerUpdate = true;
                }
                e->markAsUsed();
            }
        }
    } else if (auto touchEvent = e->getEventAs<TouchEvent>();
               touchEvent && (touchEvent->touchPoints().size() == 1)) {
        // allow interaction only for a single touch point
        const auto& touchPoint = touchEvent->touchPoints().front();

        if (touchPoint.state() == TouchState::Started) {
            hoveredSplitter_ = pickId;
            triggerUpdate = true;
        } else if (touchPoint.state() == TouchState::Finished) {
            hoveredSplitter_ = -1;
            triggerUpdate = true;
        } else if (touchPoint.state() == TouchState::Updated) {
            moveAction(touchPoint.posNormalized());
            triggerUpdate = true;
            e->markAsUsed();
        }
    }

    if (triggerUpdate && invalidate_) {
        invalidate_();
    }
}

}  // namespace inviwo
