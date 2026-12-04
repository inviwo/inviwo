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

#include <modules/hdf5/datastructures/volumehdf.h>
#include <modules/hdf5/hdf5read.h>
#include <modules/hdf5/hdf5exception.h>

#include <inviwo/core/util/formats.h>
#include <inviwo/core/util/glmfmt.h>

#include <mutex>

#include <fmt/std.h>

namespace inviwo::hdf5 {

VolumeHDF::VolumeHDF(Handle handle, std::vector<Selection> selection,
                     const VolumeReprConfig& config)
    : VolumeRepresentation{}
    , handle_{std::move(handle)}
    , selection_{std::move(selection)}
    , resolvedSelection_{}
    , volumeAxes_{}
    , dimensions_{}
    , chunkDimensions_{}
    , format_{nullptr}
    , swizzleMask_{config.swizzleMask.value_or(VolumeConfig::defaultSwizzleMask)}
    , interpolation_{config.interpolation.value_or(VolumeConfig::defaultInterpolation)}
    , wrapping_{config.wrapping.value_or(VolumeConfig::defaultWrapping)} {

    const std::scoped_lock lock{Handle::globalMutex()};
    const auto resolved =
        getVolumeConfig(handle_, selection_, VolumeConfig{.formatId = config.formatId});
    if (!resolved.formatId) {
        throw Exception{SourceContext{}, "Could not determine data format for dataset: {}{}",
                        handle_.getFilename(), handle_.getPath().toString()};
    }
    dimensions_ = resolved.dimensions.value_or(VolumeConfig::defaultDimensions);
    format_ = DataFormatBase::get(*resolved.formatId);

    // The volume axes are the (at most three) selected dimensions with more than one element
    resolvedSelection_ = resolveSelection(handle_, selection_);
    size_t axis = 0;
    for (size_t i = 0; i < resolvedSelection_.size() && axis < 3; ++i) {
        if (resolvedSelection_[i].count > 1) volumeAxes_[axis++] = i;
    }

    if (const auto chunks = ::inviwo::hdf5::getChunkDimensions(handle_)) {
        size3_t chunkDims{1};
        for (size_t a = 0; a < 3; ++a) {
            if (const auto volumeAxis = volumeAxes_[a]) chunkDims[a] = (*chunks)[*volumeAxis];
        }
        chunkDimensions_ = chunkDims;
    }
}

VolumeHDF* VolumeHDF::clone() const { return new VolumeHDF(*this); }

std::type_index VolumeHDF::getTypeIndex() const { return {typeid(VolumeHDF)}; }

const DataFormatBase* VolumeHDF::getDataFormat() const { return format_; }

void VolumeHDF::setDimensions(size3_t) {
    throw Exception{SourceContext{},
                    "Can not set the dimensions of a VolumeHDF, they are given by the selection"};
}

const size3_t& VolumeHDF::getDimensions() const { return dimensions_; }

void VolumeHDF::setSwizzleMask(const SwizzleMask& mask) { swizzleMask_ = mask; }

SwizzleMask VolumeHDF::getSwizzleMask() const { return swizzleMask_; }

void VolumeHDF::setInterpolation(InterpolationType interpolation) {
    interpolation_ = interpolation;
}

InterpolationType VolumeHDF::getInterpolation() const { return interpolation_; }

void VolumeHDF::setWrapping(const Wrapping3D& wrapping) { wrapping_ = wrapping; }

Wrapping3D VolumeHDF::getWrapping() const { return wrapping_; }

const Handle& VolumeHDF::getHandle() const { return handle_; }

const std::vector<Selection>& VolumeHDF::getSelection() const { return selection_; }

void VolumeHDF::readInto(std::span<std::byte> dst, const DataFormatBase* format) const {
    readVolumeData(handle_, selection_, dimensions_, format, dst);
}

void VolumeHDF::readInto(std::span<std::byte> dst) const { readInto(dst, format_); }

void VolumeHDF::readInto(std::span<std::byte> dst, const DataFormatBase* format, size_t zStart,
                         size_t zCount) const {
    if (zCount == 0 || zStart + zCount > dimensions_.z) {
        throw Exception{SourceContext{}, "Slab [{}, {}) out of range, volume has {} slices", zStart,
                        zStart + zCount, dimensions_.z};
    }
    const auto zAxis = volumeAxes_[2];
    if (!zAxis) {  // single slice volume, nothing to narrow
        readInto(dst, format);
        return;
    }
    auto selection = resolvedSelection_;
    auto& z = selection[*zAxis];
    z.start += zStart * z.stride;
    z.count = zCount;
    readVolumeData(handle_, selection, size3_t{dimensions_.x, dimensions_.y, zCount}, format, dst);
}

std::optional<size3_t> VolumeHDF::getChunkDimensions() const { return chunkDimensions_; }

size_t VolumeHDF::getSizeInBytes(const DataFormatBase* format) const {
    return glm::compMul(dimensions_) * format->getSizeInBytes();
}

}  // namespace inviwo::hdf5
