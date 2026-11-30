/*********************************************************************************
 *
 * Inviwo - Interactive Visualization Workshop
 *
 * Copyright (c) 2025-2026 Inviwo Foundation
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

#include <inviwo/core/datastructures/light/lightsource.h>
#include <inviwo/core/util/glmfmt.h>

#include <fmt/format.h>

#include <glm/gtx/transform.hpp>
#include <glm/gtc/epsilon.hpp>

namespace inviwo {

namespace {

LightSource makeLight(light::Variant type, const dvec3& pos, const dvec3& dir) {
    return LightSource{light::Parameters{
        .light = type,
        .modelMatrix = glm::translate(dvec3{0.5}),
        .worldMatrix = getLightTransformationMatrix(pos, dir),
    }};
}

}  // namespace

TEST(LightSource, directionRoundTrip) {
    constexpr double eps = 1e-12;
    const dvec3 pos{3.0, -2.0, 1.0};
    for (const dvec3 dir : {glm::normalize(dvec3{1.0, 2.0, -3.0}), dvec3{1.0, 0.0, 0.0},
                            dvec3{0.0, -1.0, 0.0}, dvec3{0.0, 0.0, 1.0}, dvec3{0.0, 0.0, -1.0}}) {
        const auto light = makeLight(light::Directional{}, pos, dir);
        EXPECT_TRUE(glm::all(glm::epsilonEqual(light.direction(), dir, eps)))
            << fmt::format("dir: {}", dir);
    }
}

TEST(LightSource, positionIsWorldTranslation) {
    const dvec3 pos{3.0, -2.0, 1.0};
    const auto light = makeLight(light::Point{}, pos, glm::normalize(dvec3{1.0, 2.0, -3.0}));
    EXPECT_TRUE(glm::all(glm::epsilonEqual(light.position(), pos, 1e-12)))
        << fmt::format("position: {}", light.position());
}

TEST(LightSource, typeMatchesVariant) {
    EXPECT_EQ(LightSource{light::Parameters{.light = light::Area{}}}.type(), LightSourceType::Area);
    EXPECT_EQ(LightSource{light::Parameters{.light = light::Spot{}}}.type(),
              LightSourceType::SpotLight);
    EXPECT_EQ(LightSource{}.type(), LightSourceType::Point);
    EXPECT_EQ(LightSource{light::Parameters{.light = light::Directional{}}}.type(),
              LightSourceType::Directional);
}

}  // namespace inviwo
