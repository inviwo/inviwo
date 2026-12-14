/*********************************************************************************
 *
 * Inviwo - Interactive Visualization Workshop
 *
 * Copyright (c) 2026 Inviwo Foundation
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
#include <inviwo/core/interaction/events/gestureevent.h>
#include <inviwo/core/interaction/events/mouseevent.h>
#include <inviwo/core/interaction/events/touchevent.h>
#include <inviwo/core/interaction/events/wheelevent.h>

#include <warn/push>
#include <warn/ignore/all>
#include <gtest/gtest.h>
#include <warn/pop>

namespace inviwo {

TEST(ViewManager, MouseCaptureAndRelease) {
    ViewManager views;
    views.push_back({{0, 0}, {3, 5}});
    views.push_back({{3, 0}, {4, 5}});
    const auto mouse = [&](MouseState state, MouseButtons buttons, double x, size_t index,
                           double localX) {
        MouseEvent event{MouseButton::Left,          state,           buttons,
                         KeyModifiers{flags::empty}, {x / 6.0, 0.75}, {7, 5}};
        const auto routed = views.propagateEvent(&event, [&](Event* e, size_t source) {
            EXPECT_EQ(index, source);
            auto* p = e->getAs<MouseEvent>();
            ASSERT_NE(p, nullptr);
            EXPECT_EQ(p->canvasSize(), uvec2(index == 0 ? 3 : 4, 5));
            EXPECT_EQ(p->pos(), dvec2(localX, 3));
            e->markAsUsed();
        });
        EXPECT_TRUE(routed);
        EXPECT_TRUE(event.hasBeenUsed());
        EXPECT_EQ(event.canvasSize(), uvec2(7, 5));
    };
    mouse(MouseState::Press, MouseButton::Left, 3, 1, 0);
    mouse(MouseState::Move, MouseButton::Left, 1, 1, -2);
    mouse(MouseState::Release, MouseButtons{flags::empty}, 2, 1, -1);
    mouse(MouseState::Move, MouseButtons{flags::empty}, 2, 0, 2);
}

TEST(ViewManager, SinglePixelAxis) {
    ViewManager views;
    views.push_back({{0, 0}, {3, 1}});
    views.push_back({{3, 0}, {1, 1}});
    WheelEvent wheel;
    wheel.setCanvasSize({4, 1});
    wheel.setPosNormalized({1, 0});
    const auto routed = views.propagateEvent(&wheel, [](Event* e, size_t index) {
        EXPECT_EQ(index, 1);
        auto* p = e->getAs<WheelEvent>();
        ASSERT_NE(p, nullptr);
        EXPECT_EQ(p->canvasSize(), uvec2(1));
        EXPECT_EQ(p->posNormalized(), dvec2(0));
    });
    EXPECT_TRUE(routed);
}

TEST(ViewManager, GestureAtLastPixel) {
    ViewManager views;
    views.push_back({{0, 0}, {3, 5}});
    views.push_back({{3, 0}, {4, 5}});
    const auto send = [&](GestureState state, dvec2 pos, size_t expected) {
        GestureEvent event{{0, 0}, 0, GestureType::Pan, state, pos, {7, 5}};
        return views.propagateEvent(&event, [&](Event* e, size_t view) {
            EXPECT_EQ(view, expected);
            if (state == GestureState::Started) {
                EXPECT_EQ(e->getAs<GestureEvent>()->screenPosNormalized(), dvec2(1));
            }
        });
    };
    EXPECT_TRUE(send(GestureState::Started, {1, 1}, 1));
    EXPECT_TRUE(send(GestureState::Canceled, {0, 0}, 1));
    EXPECT_FALSE(send(GestureState::Updated, {0, 0}, 1));
    EXPECT_TRUE(send(GestureState::Started, {2.0 / 6.0, 1}, 0));
    EXPECT_TRUE(send(GestureState::Finished, {1, 1}, 0));
}

TEST(ViewManager, RouteTouchesIndependentlyOfConsumption) {
    ViewManager views;
    views.push_back({{0, 0}, {3, 5}});
    views.push_back({{3, 0}, {4, 5}});
    TouchDevice device;
    TouchEvent event{{TouchPoint{1, TouchState::Started, {0, 1}, {0, 1}, {0, 1}, {7, 5}, 1},
                      TouchPoint{2, TouchState::Started, {1, 1}, {1, 1}, {1, 1}, {7, 5}, 1}},
                     &device,
                     KeyModifiers{flags::empty}};
    size_t count = 0;
    const bool routed = views.propagateEvent(&event, [&](Event* e, size_t view) {
        const auto& points = e->getAs<TouchEvent>()->touchPoints();
        ASSERT_EQ(points.size(), 1);
        EXPECT_EQ(points.front().id(), view + 1);
        EXPECT_EQ(points.front().pos(), dvec2(view == 0 ? 0 : 3, 4));
        if (view == 0) e->markAsUsed();
        ++count;
    });
    EXPECT_TRUE(routed);
    EXPECT_EQ(count, 2);
    EXPECT_FALSE(event.hasBeenUsed());
    ASSERT_EQ(event.touchPoints().size(), 1);
    EXPECT_EQ(event.touchPoints().front().id(), 2);
    EXPECT_EQ(event.touchPoints().front().pos(), dvec2(6, 4));
}

}  // namespace inviwo
