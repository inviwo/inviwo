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

#include <inviwo/basewebgpu/processors/volumeprocessors.h>
#include <inviwo/webgpu/volume/volumecompute.h>
#include <inviwo/webgpu/volume/volumewebgpu.h>
#include <inviwo/webgpu/webgpucapabilities.h>

#include <inviwo/core/common/inviwoapplication.h>
#include <inviwo/core/datastructures/volume/volume.h>
#include <inviwo/core/processors/processorstatus.h>
#include <inviwo/core/util/exception.h>

#include <cstdint>
#include <span>

namespace inviwo::webgpu {

namespace {

template <typename T>
std::span<const std::byte> bytes(const T& params) {
    static_assert(sizeof(T) % 16 == 0);
    return std::as_bytes(std::span{&params, 1});
}

vec2 normalization(const Volume& volume) {
    const auto range = volume.dataMap.dataRange;
    if (range.x == range.y) return vec2{0};
    const double scale =
        volume.getDataFormat()->getNumericType() == NumericType::UnsignedInteger ? 255.0 : 1.0;
    return vec2{dvec2{scale, -range.x} / (range.y - range.x)};
}

}  // namespace

VolumeProcessor::VolumeProcessor(InviwoApplication* app, std::string_view shader,
                                 VolumeConfig config, bool calculateRange, bool mask)
    : calculateDataRange_{"calculateDataRange_", "Calculate Data Range", calculateRange}
    , dataRange_{"dataRange", mask ? "Input Range" : "Data Range", !mask}
    , shader_{app, *this, shader}
    , config_{config}
    , mask_{mask} {
    addPorts(inport_, outport_);
    if (!mask) addProperty(calculateDataRange_);
    addProperty(dataRange_);
    isReady_.setUpdate([app, inputs = getDefaultIsReadyUpdater(this)]() -> ProcessorStatus {
        const auto* caps = app->getCapabilitiesByType<WebGPUCapabilities>();
        if (!caps || caps->info().status != Status::Ready) {
            return {ProcessorStatus::Error, "WebGPU device unavailable"};
        }
        return inputs();
    });
}

void VolumeProcessor::process() {
    const auto input = inport_.getData();
    const auto dims = input->getDimensions();
    if (dims.x < 2 || dims.y < 2 || dims.z < 2) {
        throw Exception("All WebGPU volume dimensions must be greater than one");
    }
    const auto* src = input->getRep<kind::WebGPU>();
    auto config = input->config().updateFrom(config_);
    auto result = cache_.get(config).first;
    result->copyMetaDataFrom(*input);
    auto* dst = result->getEditableRepresentation<VolumeWebGPU>();
    compute(*input, *src, *dst);
    if (mask_) {
        dataRange_.setDataRange(input->dataMap.dataRange);
        dataRange_.setValueRange(input->dataMap.valueRange);
    } else {
        if (calculateDataRange_) {
            const auto range = volumeRange(*dst);
            const auto mapped = range && range->x != range->y
                                    ? *range
                                    : DataMapper::defaultDataRangeFor(dst->getDataFormat());
            result->dataMap.dataRange = mapped;
            result->dataMap.valueRange = mapped;
        }
        dataRange_.updateFromVolume(result);
        result->dataMap.dataRange = dataRange_.getDataRange();
        result->dataMap.valueRange = dataRange_.getValueRange();
    }
    postProcess(*result);
    outport_.setData(result);
}

const ProcessorInfo VectorMagnitude::processorInfo_{"org.inviwo.webgpu.VectorMagnitude",
                                                    "Vector Magnitude (WebGPU)",
                                                    "Volume Operation",
                                                    CodeState::Experimental,
                                                    Tag{"WebGPU"},
                                                    "Compute the magnitude of each vector."_help};
const ProcessorInfo& VectorMagnitude::getProcessorInfo() const { return processorInfo_; }

VectorMagnitude::VectorMagnitude(InviwoApplication* app)
    : VolumeProcessor{app, "magnitude.wgsl", VolumeConfig{.formatId = DataFormatId::Float32},
                      true} {}

void VectorMagnitude::compute(const Volume&, const VolumeWebGPU& src, VolumeWebGPU& dst) {
    const uvec4 params{uvec3{src.getDimensions()}, src.getDataFormat()->getComponents()};
    dispatchVolume(shader_.label(), shader_.source(), bytes(params), src, dst);
}

void VectorMagnitude::postProcess(Volume& volume) {
    if (calculateDataRange_) {
        volume.dataMap.dataRange.x = 0.0;
        volume.dataMap.valueRange = volume.dataMap.dataRange;
    }
}

const ProcessorInfo VolumeBinary::processorInfo_{
    "org.inviwo.webgpu.VolumeBinary",
    "Volume Binary (WebGPU)",
    "Volume Operation",
    CodeState::Experimental,
    Tag{"WebGPU"},
    "Compare a volume with a threshold to create a mask."_help};
const ProcessorInfo& VolumeBinary::getProcessorInfo() const { return processorInfo_; }

VolumeBinary::VolumeBinary(InviwoApplication* app)
    : VolumeProcessor{app, "binary.wgsl",
                      VolumeConfig{.formatId = DataFormatId::UInt8,
                                   .swizzleMask = swizzlemasks::luminance,
                                   .valueAxis = Axis{.name = "mask", .unit = Unit{}},
                                   .dataRange = dvec2{0, 255},
                                   .valueRange = dvec2{0, 255}},
                      false, true}
    , dataSpace_{"dataSpace",
                 "Data Space",
                 {{"data", "Data Range", DataMapper::Space::Data},
                  {"normalized", "Normalized Range", DataMapper::Space::Normalized},
                  {"value", "Value Range", DataMapper::Space::Value}},
                 1}
    , threshold_{"threshold", "Threshold", util::ordinalSymmetricVector(0.5f, 1.0f).setInc(0.0001f)}
    , op_{"operator",
          "Operator",
          {{"greaterthen", ">", 0},
           {"greaterthenorequal", ">=", 1},
           {"lessthen", "<", 2},
           {"lessthenorequal", "<=", 3},
           {"equal", "==", 4},
           {"notequal", "!=", 5}}} {
    addProperties(dataSpace_, threshold_, op_);
}

void VolumeBinary::compute(const Volume& input, const VolumeWebGPU& src, VolumeWebGPU& dst) {
    const auto& dm = input.dataMap;
    float threshold = threshold_.get();
    switch (dataSpace_.get()) {
        case DataMapper::Space::Data:
            threshold = static_cast<float>(dm.mapFromDataToNormalized(threshold));
            break;
        case DataMapper::Space::Value:
            threshold = static_cast<float>(dm.mapFromValueToNormalized(threshold));
            break;
        default: break;
    }
    struct alignas(16) Params {
        float threshold;
        uint32_t comparison;
        uint32_t padding[2];
    };
    const Params params{threshold, static_cast<uint32_t>(op_.get()), {}};
    dispatchVolume(shader_.label(), shader_.source(), bytes(params), src, dst);
}

const ProcessorInfo VolumeDiff::processorInfo_{"org.inviwo.webgpu.VolumeDiff",
                                               "Volume Difference (WebGPU)",
                                               "Volume Operation",
                                               CodeState::Experimental,
                                               Tag{"WebGPU"},
                                               "Subtract two normalized volumes."_help};
const ProcessorInfo& VolumeDiff::getProcessorInfo() const { return processorInfo_; }

VolumeDiff::VolumeDiff(InviwoApplication* app)
    : VolumeProcessor{app, "difference.wgsl", {}, false} {
    addPort(second_);
}

void VolumeDiff::compute(const Volume& input, const VolumeWebGPU& src, VolumeWebGPU& dst) {
    const auto second = second_.getData();
    const auto wrap = second->getWrapping();
    struct alignas(16) Params {
        vec4 maps;
        uvec4 sampling;
    };
    static_assert(sizeof(Params) == 32);
    const Params params{{normalization(input), normalization(*second)},
                        {static_cast<uint32_t>(wrap[0]), static_cast<uint32_t>(wrap[1]),
                         static_cast<uint32_t>(wrap[2]),
                         second->getInterpolation() == InterpolationType::Linear ? 1u : 0u}};
    dispatchVolume(shader_.label(), shader_.source(), bytes(params), src, dst,
                   second->getRep<kind::WebGPU>());
}

}  // namespace inviwo::webgpu
