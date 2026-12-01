/*********************************************************************************
 *
 * Inviwo - Interactive Visualization Workshop
 *
 * Copyright (c) 2015-2026 Inviwo Foundation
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

#include <modules/opencl/light/packedlightsource.h>

#include <inviwo/core/util/stdextensions.h>

#include <glm/trigonometric.hpp>

namespace inviwo {

namespace {

float lightArea(const LightSource& ls) {
    return std::visit(util::overloaded{
                          [](const light::Area& a) { return static_cast<float>(a.area()); },
                          [](const light::Point& p) { return static_cast<float>(p.area()); },
                          [](const auto&) { return 0.0f; },
                      },
                      ls.light);
}

// cos(fov / 2), only meaningful for the cone light
float lightCosFOV(const LightSource& ls) {
    if (const auto* spot = std::get_if<light::Spot>(&ls.light)) {
        return static_cast<float>(spot->partialVisibilityCos());
    }
    return 0.0f;
}

vec2 lightSize(const LightSource& ls) {
    if (const auto* area = std::get_if<light::Area>(&ls.light)) {
        return vec2{area->size};
    }
    return vec2{0.0f};
}

}  // namespace

PackedLightSource baseLightToPackedLight(const LightSource* lightsource, float radianceScale) {
    PackedLightSource light;
    light.tm = mat4{lightsource->getCoordinateTransformer().getModelToWorldMatrix()};
    light.radiance = vec4(radianceScale * vec3{lightsource->intensity}, 1.f);
    light.type = static_cast<int>(lightsource->type());
    light.area = lightArea(*lightsource);
    light.cosFOV = lightCosFOV(*lightsource);
    light.size = lightSize(*lightsource);
    return light;
}

PackedLightSource baseLightToPackedLight(const LightSource* lightsource, float radianceScale,
                                         const mat4& transformLightMat) {
    PackedLightSource light;
    light.tm =
        transformLightMat * mat4{lightsource->getCoordinateTransformer().getModelToWorldMatrix()};
    light.radiance = vec4(radianceScale * vec3{lightsource->intensity}, 1.f);
    light.type = static_cast<int>(lightsource->type());
    light.area = lightArea(*lightsource);
    light.cosFOV = lightCosFOV(*lightsource);
    // Transform width and height.
    const mat4 invTransform = glm::inverse(light.tm);
    const vec2 size = lightSize(*lightsource);
    const vec4 transformedWidth = invTransform * vec4(size.x, 0.f, 0.f, 0.f);
    const vec4 transformedHeight = invTransform * vec4(0.f, size.y, 0.f, 0.f);
    light.size.x = glm::length(vec3(transformedWidth));
    light.size.y = glm::length(vec3(transformedHeight));

    return light;
}

}  // namespace inviwo
