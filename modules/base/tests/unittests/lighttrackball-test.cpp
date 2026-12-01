/*********************************************************************************
 *
 * Inviwo - Interactive Visualization Workshop
 *
 * Copyright (c) 2019-2026 Inviwo Foundation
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

#include <warn/push>
#include <warn/ignore/all>
#include <gtest/gtest.h>
#include <warn/pop>

#include <modules/base/processors/lightsourceprocessor.h>

#include <inviwo/core/properties/cameraproperty.h>
#include <inviwo/core/properties/positionproperty.h>
#include <inviwo/core/util/glmfmt.h>

#include <fmt/format.h>

#include <glm/gtc/epsilon.hpp>
#include <glm/gtx/rotate_vector.hpp>

namespace inviwo {

namespace {

constexpr double eps = 1e-6;

struct LightFixture {
    // Camera on +z looking at the origin, screen right is +x, screen up is +y
    CameraProperty camera{
        "camera", "Camera", nullptr, dvec3{0.0, 0.0, 10.0}, dvec3{0.0}, dvec3{0.0, 1.0, 0.0}};
    PositionProperty light{"light", "Light", vec3{0.0f, 0.0f, 5.0f}, CoordinateSpace::World,
                           &camera};
    LightTrackballObject object{&light, &camera};

    dvec3 lightPos() const { return dvec3{light.get(CoordinateSpace::World)}; }
};

::testing::AssertionResult near(const dvec3& a, const dvec3& b) {
    if (glm::all(glm::epsilonEqual(a, b, eps))) return ::testing::AssertionSuccess();
    return ::testing::AssertionFailure() << fmt::format("{} != {}", a, b);
}

}  // namespace

TEST(LightTrackball, exposesCameraFrame) {
    LightFixture s;
    EXPECT_TRUE(near(s.object.getLookFrom(), s.camera.getLookFrom()));
    EXPECT_TRUE(near(s.object.getLookTo(), s.camera.getLookTo()));
    EXPECT_TRUE(near(s.object.getLookUp(), s.camera.getLookUp()));
}

TEST(LightTrackball, dragRightMovesNearLightRight) {
    LightFixture s;
    // A drag to the right makes the trackball orbit the camera to the left (about up),
    // so that the scene appears to follow the mouse. The light should do the same.
    const double angle = 0.3;
    const dvec3 newFrom = glm::rotate(s.camera.getLookFrom(), -angle, s.camera.getLookUp());
    s.object.setLook(newFrom, s.camera.getLookTo(), s.camera.getLookUp());

    EXPECT_TRUE(near(s.lightPos(), dvec3{5.0 * std::sin(angle), 0.0, 5.0 * std::cos(angle)}));
    EXPECT_GT(s.lightPos().x, 0.0);
    // the camera itself is untouched
    EXPECT_TRUE(near(s.camera.getLookFrom(), dvec3{0.0, 0.0, 10.0}));
    EXPECT_TRUE(near(s.camera.getLookUp(), dvec3{0.0, 1.0, 0.0}));
}

TEST(LightTrackball, dragUpMovesNearLightUp) {
    LightFixture s;
    // Orbit the camera down about screen right (+x), the light should move up
    const double angle = 0.3;
    const dvec3 right{1.0, 0.0, 0.0};
    const dvec3 newFrom = glm::rotate(s.camera.getLookFrom(), angle, right);
    const dvec3 newUp = glm::rotate(s.camera.getLookUp(), angle, right);
    s.object.setLook(newFrom, s.camera.getLookTo(), newUp);

    EXPECT_GT(s.lightPos().y, 0.0);
    EXPECT_NEAR(glm::length(s.lightPos()), 5.0, eps);
    EXPECT_NEAR(s.lightPos().x, 0.0, eps);
}

TEST(LightTrackball, rotatesAboutCameraLookTo) {
    LightFixture s;
    s.camera.setLookTo(dvec3{1.0, 2.0, 3.0});
    s.camera.setLookFrom(dvec3{1.0, 2.0, 13.0});
    const dvec3 before = s.lightPos();
    const double distBefore = glm::distance(before, s.camera.getLookTo());

    const dvec3 newFrom =
        s.camera.getLookTo() +
        glm::rotate(s.camera.getLookFrom() - s.camera.getLookTo(), -0.7, s.camera.getLookUp());
    s.object.setLook(newFrom, s.camera.getLookTo(), s.camera.getLookUp());

    EXPECT_NEAR(glm::distance(s.lightPos(), s.camera.getLookTo()), distBefore, eps);
    EXPECT_FALSE(near(s.lightPos(), before));
}

TEST(LightTrackball, identityLookIsNoop) {
    LightFixture s;
    const dvec3 before = s.lightPos();
    s.object.setLook(s.camera.getLookFrom(), s.camera.getLookTo(), s.camera.getLookUp());
    EXPECT_TRUE(near(s.lightPos(), before));
}

TEST(LightTrackball, zoomMovesTowardsLookTo) {
    LightFixture s;
    s.object.zoom({.factor = dvec2{0.0, 0.5}});
    EXPECT_TRUE(near(s.lightPos(), dvec3{0.0, 0.0, 2.5}));
}

}  // namespace inviwo
