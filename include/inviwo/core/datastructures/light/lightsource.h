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

#pragma once

#include <inviwo/core/common/inviwocoredefine.h>
#include <inviwo/core/datastructures/spatialdata.h>
#include <inviwo/core/util/fmtutils.h>
#include <inviwo/core/util/enumtraits.h>
#include <inviwo/core/util/glmvec.h>
#include <inviwo/core/util/glmmat.h>

#include <glm/gtc/constants.hpp>
#include <glm/trigonometric.hpp>

#include <cmath>
#include <cstdint>
#include <variant>

namespace inviwo {

class Document;

enum class LightSourceType : std::uint8_t { Area = 0, SpotLight, Point, Directional };

IVW_CORE_API std::string_view enumToStr(LightSourceType lt);

template <>
struct EnumTraits<LightSourceType> {
    static constexpr std::string_view name() { return "LightSourceType"; }
};

namespace light {

/**
 * Planar area light, emitting light in all directions from a plane of @p size with the normal
 * LightSource::direction().
 */
struct Area {
    static constexpr LightSourceType type = LightSourceType::Area;
    dvec2 size{1.0};  ///< Width and height in world space

    double area() const { return size.x * size.y; }
};

/**
 * Spot light, emitting light in a cone around LightSource::direction(). Angles are given in
 * degrees.
 */
struct Spot {
    static constexpr LightSourceType type = LightSourceType::SpotLight;
    double coneRadiusAngle{1.0};   ///< Cone radius angle in degrees
    double coneFallOffAngle{1.0};  ///< Fall off angle in degrees, added to the cone radius

    /// Cosine of the cone radius angle, for checking full visibility inside the cone
    double fullVisibilityCos() const { return std::cos(glm::radians(coneRadiusAngle)); }
    /// Cosine of the cone radius plus fall off angle, for checking partial visibility
    double partialVisibilityCos() const {
        return std::cos(glm::radians(coneRadiusAngle + coneFallOffAngle));
    }
};

/**
 * Point light, emitting light uniformly in all directions from a sphere of @p radius around
 * LightSource::position().
 */
struct Point {
    static constexpr LightSourceType type = LightSourceType::Point;
    double radius{0.0};  ///< Radius in world space

    double area() const { return 4.0 * glm::pi<double>() * radius * radius; }
};

/**
 * Directional light, emitting parallel light rays along LightSource::direction().
 */
struct Directional {
    static constexpr LightSourceType type = LightSourceType::Directional;
};

/**
 * The type-specific part of a LightSource. The alternatives are ordered like LightSourceType so
 * that `variant.index()` maps directly onto the enum.
 */
using Variant = std::variant<Area, Spot, Point, Directional>;

static_assert(std::variant_alternative_t<0, Variant>::type == LightSourceType::Area);
static_assert(std::variant_alternative_t<1, Variant>::type == LightSourceType::SpotLight);
static_assert(std::variant_alternative_t<2, Variant>::type == LightSourceType::Point);
static_assert(std::variant_alternative_t<3, Variant>::type == LightSourceType::Directional);

/**
 * All state of a LightSource, used to construct one in a single expression.
 * @code
 * auto spot = std::make_shared<LightSource>(light::Parameters{
 *     .light = light::Spot{.coneRadiusAngle = 30.0},
 *     .intensity = dvec3{0.5},
 *     .worldMatrix = getLightTransformationMatrix(pos, dir),
 * });
 * @endcode
 */
struct Parameters {
    Variant light{Point{}};
    /// Color of light source, flux density per solid angle (given in watt per steradian W*s*r^-1)
    dvec3 intensity{1.0};
    bool enabled{true};
    glm::dmat4 modelMatrix{1.0};
    glm::dmat4 worldMatrix{1.0};
};

}  // namespace light

/**
 * A light source in the scene. The common parameters are public members, the type specific
 * parameters are held in @p light, see light::Variant. Position and orientation are given by the
 * SpatialEntity model and world matrices, see getLightTransformationMatrix(), position(), and
 * direction(). All state can be passed to the constructor using light::Parameters.
 *
 * @code
 * if (const auto* s = std::get_if<light::Spot>(&lightSource.light)) { ... }
 * @endcode
 */
class IVW_CORE_API LightSource final : public SpatialEntity {
public:
    explicit LightSource(const light::Parameters& params = {});
    LightSource(const LightSource&) = default;
    LightSource(LightSource&&) noexcept = default;
    LightSource& operator=(const LightSource&) = default;
    LightSource& operator=(LightSource&&) noexcept = default;
    virtual ~LightSource() = default;

    virtual LightSource* clone() const override;
    virtual const Axis* getAxis(size_t) const override { return nullptr; }

    LightSourceType type() const { return static_cast<LightSourceType>(light.index()); }

    /**
     * Get radiant flux (color) of light source.
     * @return Radiant flux in watt.
     */
    dvec3 power() const;

    /**
     * Get the world space position of the light source, i.e. the origin of the model space
     * transformed to world space.
     */
    dvec3 position() const;

    /**
     * Get the normalized world space direction of the light source, i.e. the model space z-axis
     * transformed to world space. For an area light this is the plane normal.
     * @see getLightTransformationMatrix
     */
    dvec3 direction() const;

    Document getInfo() const;

    light::Variant light{light::Point{}};

    /// Color of light source, flux density per solid angle (given in watt per steradian W*s*r^-1)
    dvec3 intensity{1.0};
    bool enabled{true};

    static constexpr uvec3 colorCode{128, 64, 196};
    static constexpr std::string_view classIdentifier{"org.inviwo.LightSource"};
    static constexpr std::string_view dataName{"LightSource"};
};

/**
 * @brief Encodes the position and direction in a matrix.
 *
 * Light source position is extracted using:
 * `p = M * vec4(0, 0, 0, 1)`
 * And the light source direction using:
 * `d = normalize(M * vec4(0, 0, 1, 0))`
 * @param pos Light source position.
 * @param dir Light source direction.
 * @return Transformation from light source model space to world space.
 */
IVW_CORE_API dmat4 getLightTransformationMatrix(const dvec3& pos, const dvec3& dir);

}  // namespace inviwo

#ifndef DOXYGEN_SHOULD_SKIP_THIS
template <>
struct fmt::formatter<inviwo::LightSourceType> : inviwo::FlagFormatter<inviwo::LightSourceType> {};
#endif
