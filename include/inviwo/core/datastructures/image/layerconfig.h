/*********************************************************************************
 *
 * Inviwo - Interactive Visualization Workshop
 *
 * Copyright (c) 2024-2026 Inviwo Foundation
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

#include <inviwo/core/datastructures/image/imagetypes.h>
#include <inviwo/core/datastructures/datamapper.h>
#include <inviwo/core/datastructures/unitsystem.h>
#include <inviwo/core/util/formats.h>

#include <optional>
#include <glm/vec2.hpp>
#include <glm/mat4x4.hpp>

namespace inviwo {

struct IVW_CORE_API LayerReprConfig {
    std::optional<size2_t> dimensions = std::nullopt;
    std::optional<DataFormatId> formatId = std::nullopt;
    std::optional<LayerType> type = std::nullopt;
    std::optional<SwizzleMask> swizzleMask = std::nullopt;
    std::optional<InterpolationType> interpolation = std::nullopt;
    std::optional<Wrapping2D> wrapping = std::nullopt;
};

struct IVW_CORE_API LayerConfig {
    std::optional<size2_t> dimensions = std::nullopt;
    std::optional<DataFormatId> formatId = std::nullopt;
    std::optional<LayerType> type = std::nullopt;
    std::optional<SwizzleMask> swizzleMask = std::nullopt;
    std::optional<InterpolationType> interpolation = std::nullopt;
    std::optional<Wrapping2D> wrapping = std::nullopt;
    std::optional<Axis> xAxis = std::nullopt;
    std::optional<Axis> yAxis = std::nullopt;
    std::optional<Axis> valueAxis = std::nullopt;
    std::optional<glm::dvec2> dataRange = std::nullopt;
    std::optional<glm::dvec2> valueRange = std::nullopt;
    std::optional<glm::dmat4> model = std::nullopt;
    std::optional<glm::dmat4> world = std::nullopt;

    static constexpr auto defaultDimensions = size2_t(8, 8);
    static constexpr auto defaultFormatId = DataVec4UInt8::id();
    static constexpr auto defaultType = LayerType::Color;
    static constexpr auto defaultSwizzleMask = swizzlemasks::rgba;
    static constexpr auto defaultInterpolation = InterpolationType::Linear;
    static constexpr auto defaultWrapping = wrapping2d::clampAll;
    static inline const auto defaultXAxis = Axis{.name = "x", .unit = Unit{}};
    static inline const auto defaultYAxis = Axis{.name = "y", .unit = Unit{}};
    static inline const auto defaultValueAxis = Axis{};
    static constexpr glm::dvec2 defaultDataRange(DataFormatId formatId = defaultFormatId);
    static constexpr glm::dvec2 defaultValueRange(DataFormatId formatId = defaultFormatId);
    static constexpr auto defaultModel = glm::dmat4{1.0f};
    static constexpr auto defaultWorld = glm::dmat4{1.0f};

    DataMapper dataMap() const;
    DataMapper dataMap(const DataMapper& defaultMapper) const;
    LayerConfig& updateFrom(const LayerConfig& config);
    [[nodiscard]] LayerReprConfig reprConfig() const;
    [[nodiscard]] LayerConfig orDefault() const;

    friend bool operator==(const LayerConfig&, const LayerConfig&) = default;

    static glm::dmat4 aspectPreservingModelMatrixFromDimensions(size2_t dimensions);

    constexpr auto values() {
        return std::tie(dimensions, formatId, type, swizzleMask, interpolation, wrapping, xAxis, yAxis,
                        valueAxis, dataRange, valueRange, model, world);
    }
    constexpr auto values() const {
        return std::tie(dimensions, formatId, type, swizzleMask, interpolation, wrapping, xAxis, yAxis,
                        valueAxis, dataRange, valueRange, model, world);
    }
    static constexpr auto defaults() {
        return std::tuple(defaultDimensions, defaultFormatId, defaultType, defaultSwizzleMask,
                          defaultInterpolation, defaultWrapping, defaultXAxis, defaultYAxis,
                          defaultValueAxis, defaultDataRange(), defaultValueRange(), defaultModel,
                          defaultWorld);
    }
    static constexpr auto names() {
        return std::to_array<std::string_view>(
            {"dimensions", "formatId", "type", "swizzleMask", "interpolation", "wrapping", "xAxis", "yAxis",
             "valueAxis", "dataRange", "valueRange", "model", "world"});
    }
};

constexpr dvec2 LayerConfig::defaultDataRange(DataFormatId formatId) {
    return DataMapper::defaultDataRangeFor(DataFormatBase::get(formatId));
}
constexpr dvec2 LayerConfig::defaultValueRange(DataFormatId formatId) {
    return defaultDataRange(formatId);
}

}  // namespace inviwo
