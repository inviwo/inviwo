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

#pragma once

#include <inviwo/webgpu/webgpumoduledefine.h>
#include <inviwo/webgpu/webgpuruntime.h>
#include <inviwo/core/datastructures/volume/volumerepresentation.h>

#include <memory>
#include <span>
#include <typeindex>

namespace inviwo {

class IVW_MODULE_WEBGPU_API VolumeWebGPU : public VolumeRepresentation {
public:
    VolumeWebGPU(webgpu::Runtime& runtime, const VolumeReprConfig& config);
    VolumeWebGPU(const VolumeWebGPU& rhs);
    VolumeWebGPU& operator=(const VolumeWebGPU&) = delete;
    ~VolumeWebGPU() override;
    VolumeWebGPU* clone() const override;

    std::type_index getTypeIndex() const override;
    const DataFormatBase* getDataFormat() const override;
    void updateResource(const ResourceMeta& meta) const override;
    const size3_t& getDimensions() const override { return dimensions_; }
    void setDimensions(size3_t dimensions) override;
    SwizzleMask getSwizzleMask() const override { return swizzle_; }
    void setSwizzleMask(const SwizzleMask& mask) override { swizzle_ = mask; }
    InterpolationType getInterpolation() const override { return interpolation_; }
    void setInterpolation(InterpolationType value) override { interpolation_ = value; }
    Wrapping3D getWrapping() const override { return wrapping_; }
    void setWrapping(const Wrapping3D& value) override { wrapping_ = value; }

    size_t sizeInBytes() const;
    size_t allocationSize() const;
    void upload(std::span<const std::byte> data);
    void download(std::span<std::byte> data) const;

    struct VoxelSample {
        dvec4 value;
        dvec4 normalized;
    };
    /** Read one zero-based voxel in storage order, with the same conversions as VolumeRAM. */
    VoxelSample readVoxel(size3_t pos) const;

    const webgpu::Allocation& resource() const { return *allocation_; }
    webgpu::Allocation& resource() { return *allocation_; }

private:
    size3_t dimensions_;
    SwizzleMask swizzle_;
    InterpolationType interpolation_;
    Wrapping3D wrapping_;
    std::unique_ptr<webgpu::Allocation> allocation_;
};

namespace kind {
struct WebGPU {};
}  // namespace kind

template <>
struct representation_traits<Volume, kind::WebGPU> {
    using type = VolumeWebGPU;
};

}  // namespace inviwo
