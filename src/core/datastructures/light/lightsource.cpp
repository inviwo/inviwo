/*********************************************************************************
 *
 * Inviwo - Interactive Visualization Workshop
 *
 * Copyright (c) 2013-2026 Inviwo Foundation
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

#include <inviwo/core/datastructures/light/lightsource.h>

#include <inviwo/core/util/document.h>
#include <inviwo/core/util/docutils.h>
#include <inviwo/core/util/exception.h>
#include <inviwo/core/util/glmfmt.h>
#include <inviwo/core/util/stdextensions.h>

#include <fmt/format.h>

#include <glm/trigonometric.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtx/transform.hpp>

#include <cmath>

namespace inviwo {

std::string_view enumToStr(LightSourceType lt) {
    switch (lt) {
        case LightSourceType::Area:        return "Area";
        case LightSourceType::SpotLight:   return "SpotLight";
        case LightSourceType::Point:       return "Point";
        case LightSourceType::Directional: return "Directional";
    }
    throw Exception(SourceContext{}, "Found invalid LightSourceType enum value '{}'",
                    static_cast<int>(lt));
}

dmat4 getLightTransformationMatrix(const dvec3& pos, const dvec3& dir) {
    const dvec3 zAxis{0.0, 0.0, 1.0};
    const dvec3 axis = glm::cross(zAxis, dir);
    // Check if the direction is parallel to the z-axis
    // to avoid division by zero in glm::normalize(axis).
    if (glm::all(glm::lessThan(glm::abs(axis), dvec3{glm::epsilon<double>()}))) {
        // Direction is parallel to z-axis.
        // Apply rotation by 180 degrees if the direction is along negative z-axis
        const double angle = dir.z < 0.0 ? -glm::pi<double>() : 0.0;
        return glm::translate(pos) * glm::rotate(angle, dvec3{0.0, 1.0, 0.0});
    } else {
        const double angle = std::acos(glm::dot(zAxis, dir));
        return glm::translate(pos) * glm::rotate(angle, glm::normalize(axis));
    }
}

LightSource::LightSource(const light::Parameters& params)
    : SpatialEntity(params.modelMatrix, params.worldMatrix)
    , light{params.light}
    , intensity{params.intensity}
    , enabled{params.enabled} {}

LightSource* LightSource::clone() const { return new LightSource(*this); }

dvec3 LightSource::power() const {
    return std::visit(
        util::overloaded{
            [&](const light::Area& area) { return intensity * area.area() * glm::pi<double>(); },
            [&](const light::Spot& spot) {
                return intensity * glm::two_pi<double>() *
                       (1.0 - 5.0 * (std::cos(glm::radians(spot.coneRadiusAngle)) +
                                     std::cos(glm::radians(spot.coneFallOffAngle))));
            },
            [&](const light::Point& point) { return intensity * point.area(); },
            [&](const light::Directional&) { return intensity * glm::pi<double>(); },
        },
        light);
}

dvec3 LightSource::position() const {
    return dvec3{getCoordinateTransformer().getModelToWorldMatrix()[3]};
}

dvec3 LightSource::direction() const {
    return glm::normalize(
        dvec3{getCoordinateTransformer().getModelToWorldMatrix() * dvec4{0.0, 0.0, 1.0, 0.0}});
}

Document LightSource::getInfo() const {
    using P = Document::PathComponent;
    using H = utildoc::TableBuilder::Header;
    Document doc;
    doc.append("b", "LightSource", {{"style", "color:white;"}});
    utildoc::TableBuilder tb(doc.handle(), P::end());
    tb(H("Type"), type());
    tb(H("Enabled"), enabled);
    tb(H("Intensity [Ws/rad]"), intensity);
    tb(H("Radiant Flux [W]"), power());

    std::visit(util::overloaded{
                   [&](const light::Area& area) {
                       tb(H("Normal"), direction());
                       tb(H("Size"), area.size);
                   },
                   [&](const light::Spot& spot) {
                       tb(H("Position"), position());
                       tb(H("Direction"), direction());
                       tb(H("Cone Angle"), spot.coneRadiusAngle);
                       tb(H("Falloff Angle"), spot.coneFallOffAngle);
                   },
                   [&](const light::Point& point) {
                       tb(H("Position"), position());
                       tb(H("Radius"), point.radius);
                   },
                   [&](const light::Directional&) { tb(H("Direction"), direction()); },
               },
               light);
    return doc;
}

}  // namespace inviwo
