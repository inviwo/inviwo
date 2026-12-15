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

#include <inviwo/webgpu/buffer/bufferwebgpu.h>
#include <inviwo/webgpu/image/layerwebgpu.h>
#include <inviwo/webgpu/volume/volumewebgpu.h>

#include <inviwo/core/resourcemanager/resource.h>
#include <inviwo/core/util/formatdispatching.h>
#include <inviwo/core/util/glmconvert.h>
#include "allocation.h"

#include <utility>

namespace inviwo {

namespace {

webgpu::Kind layerKind(LayerType type) {
    switch (type) {
        case LayerType::Depth:   return webgpu::Kind::Depth;
        case LayerType::Picking: return webgpu::Kind::Picking;
        default:                 return webgpu::Kind::Layer;
    }
}

}  // namespace

BufferWebGPU::BufferWebGPU(webgpu::Runtime& runtime, size_t size, const DataFormatBase* format,
                           BufferUsage usage, BufferTarget target)
    : BufferRepresentation{usage, target}
    , allocation_{std::make_unique<webgpu::Allocation>(
          runtime, target == BufferTarget::Index ? webgpu::Kind::Index : webgpu::Kind::Vertex,
          format, size3_t{size, 1, 1})} {}

size_t BufferWebGPU::getSize() const { return allocation_->extent.x; }

void BufferWebGPU::setSize(size_t size) {
    if (size == getSize()) return;
    auto replacement = allocation_->resized({size, 1, 1});
    if (size && getSize()) allocation_->copyTo(*replacement);
    allocation_ = std::move(replacement);
}

BufferWebGPU::BufferWebGPU(const BufferWebGPU& rhs)
    : BufferRepresentation{rhs}, allocation_{rhs.allocation_->clone()} {}

BufferWebGPU::~BufferWebGPU() = default;
BufferWebGPU* BufferWebGPU::clone() const { return new BufferWebGPU(*this); }
std::type_index BufferWebGPU::getTypeIndex() const { return typeid(BufferWebGPU); }
const DataFormatBase* BufferWebGPU::getDataFormat() const { return allocation_->format; }
size_t BufferWebGPU::sizeInBytes() const { return allocation_->logicalBytes; }
size_t BufferWebGPU::allocationSize() const { return allocation_->physicalBytes; }

void BufferWebGPU::upload(std::span<const std::byte> data) { allocation_->upload(data); }
void BufferWebGPU::download(std::span<std::byte> data) const { allocation_->download(data); }
void BufferWebGPU::updateResource(const ResourceMeta& meta) const {
    allocation_->label(meta.source);
}

LayerWebGPU::LayerWebGPU(webgpu::Runtime& runtime, const LayerReprConfig& config)
    : LayerRepresentation{config.type.value_or(LayerConfig::defaultType)}
    , dimensions_{config.dimensions.value_or(LayerConfig::defaultDimensions)}
    , swizzle_{config.swizzleMask.value_or(LayerConfig::defaultSwizzleMask)}
    , interpolation_{config.interpolation.value_or(LayerConfig::defaultInterpolation)}
    , wrapping_{config.wrapping.value_or(LayerConfig::defaultWrapping)}
    , allocation_{std::make_unique<webgpu::Allocation>(
          runtime, layerKind(getLayerType()),
          DataFormatBase::get(config.formatId.value_or(LayerConfig::defaultFormatId)),
          size3_t{dimensions_, 1})} {}

void LayerWebGPU::setDimensions(size2_t dimensions) {
    if (dimensions == dimensions_) return;
    allocation_ = allocation_->resized(size3_t{dimensions, 1});
    dimensions_ = dimensions;
}

LayerWebGPU::LayerWebGPU(const LayerWebGPU& rhs)
    : LayerRepresentation{rhs}
    , dimensions_{rhs.dimensions_}
    , swizzle_{rhs.swizzle_}
    , interpolation_{rhs.interpolation_}
    , wrapping_{rhs.wrapping_}
    , allocation_{rhs.allocation_->clone()} {}

LayerWebGPU::~LayerWebGPU() = default;
LayerWebGPU* LayerWebGPU::clone() const { return new LayerWebGPU(*this); }
std::type_index LayerWebGPU::getTypeIndex() const { return typeid(LayerWebGPU); }
const DataFormatBase* LayerWebGPU::getDataFormat() const { return allocation_->format; }
size_t LayerWebGPU::sizeInBytes() const { return allocation_->logicalBytes; }
size_t LayerWebGPU::allocationSize() const { return allocation_->physicalBytes; }

void LayerWebGPU::upload(std::span<const std::byte> data) { allocation_->upload(data); }
void LayerWebGPU::download(std::span<std::byte> data) const { allocation_->download(data); }
void LayerWebGPU::updateResource(const ResourceMeta& meta) const {
    allocation_->label(meta.source);
}

bool LayerWebGPU::copyRepresentationsTo(LayerRepresentation* target) const {
    auto* dst = dynamic_cast<LayerWebGPU*>(target);
    if (!dst || getLayerType() != dst->getLayerType() || getDataFormat() != dst->getDataFormat()) {
        return false;
    }
    allocation_->copyTo(*dst->allocation_);
    return true;
}

VolumeWebGPU::VolumeWebGPU(webgpu::Runtime& runtime, const VolumeReprConfig& config)
    : dimensions_{config.dimensions.value_or(VolumeConfig::defaultDimensions)}
    , swizzle_{config.swizzleMask.value_or(VolumeConfig::defaultSwizzleMask)}
    , interpolation_{config.interpolation.value_or(VolumeConfig::defaultInterpolation)}
    , wrapping_{config.wrapping.value_or(VolumeConfig::defaultWrapping)}
    , allocation_{std::make_unique<webgpu::Allocation>(
          runtime, webgpu::Kind::Volume,
          DataFormatBase::get(config.formatId.value_or(VolumeConfig::defaultFormatId)),
          dimensions_)} {}

void VolumeWebGPU::setDimensions(size3_t dimensions) {
    if (dimensions == dimensions_) return;
    allocation_ = allocation_->resized(dimensions);
    dimensions_ = dimensions;
}

VolumeWebGPU::VolumeWebGPU(const VolumeWebGPU& rhs)
    : VolumeRepresentation{rhs}
    , dimensions_{rhs.dimensions_}
    , swizzle_{rhs.swizzle_}
    , interpolation_{rhs.interpolation_}
    , wrapping_{rhs.wrapping_}
    , allocation_{rhs.allocation_->clone()} {}

VolumeWebGPU::~VolumeWebGPU() = default;
VolumeWebGPU* VolumeWebGPU::clone() const { return new VolumeWebGPU(*this); }
std::type_index VolumeWebGPU::getTypeIndex() const { return typeid(VolumeWebGPU); }
const DataFormatBase* VolumeWebGPU::getDataFormat() const { return allocation_->format; }
size_t VolumeWebGPU::sizeInBytes() const { return allocation_->logicalBytes; }
size_t VolumeWebGPU::allocationSize() const { return allocation_->physicalBytes; }

void VolumeWebGPU::upload(std::span<const std::byte> data) { allocation_->upload(data); }
void VolumeWebGPU::download(std::span<std::byte> data) const { allocation_->download(data); }

VolumeWebGPU::VoxelSample VolumeWebGPU::readVoxel(size3_t pos) const {
    return dispatching::singleDispatch<VoxelSample, dispatching::filter::All>(
        getDataFormatId(), [&]<typename T>() {
            T value{};
            allocation_->readTexel(pos, std::as_writable_bytes(std::span{&value, 1}));
            return VoxelSample{util::glm_convert<dvec4>(value),
                               util::glm_convert_normalized<dvec4>(value)};
        });
}

void VolumeWebGPU::updateResource(const ResourceMeta& meta) const {
    allocation_->label(meta.source);
}

}  // namespace inviwo
