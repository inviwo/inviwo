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

#include "allocation.h"

#include <inviwo/core/util/exception.h>

#include <algorithm>
#include <array>
#include <cstring>
#include <vector>

namespace inviwo::webgpu {

namespace {

// Cap a single mapping and reuse one readback buffer per device. The device
// mutex is held until Unmap, independently of Inviwo's representation locks.
constexpr size_t stagingLimit = 8 * 1024 * 1024;

size_t alignTo(size_t value, size_t alignment) {
    return (value + alignment - 1) / alignment * alignment;
}

wgpu::Buffer stagingBuffer(Device& state, size_t bytes) {
    if (!state.staging || state.stats.stagingBytes < bytes) {
        wgpu::BufferDescriptor desc{};
        desc.label = "Inviwo WebGPU readback";
        desc.size = bytes;
        desc.usage = wgpu::BufferUsage::CopyDst | wgpu::BufferUsage::MapRead;
        state.device.PushErrorScope(wgpu::ErrorFilter::Validation);
        auto staging = state.device.CreateBuffer(&desc);
        state.checkValidation("Allocate staging buffer");
        state.staging = std::move(staging);
        state.stats.stagingBytes = bytes;
    }
    return state.staging;
}

wgpu::Extent3D nativeExtent(size3_t dimensions) {
    return {static_cast<uint32_t>(dimensions.x), static_cast<uint32_t>(dimensions.y),
            static_cast<uint32_t>(dimensions.z)};
}

// Encode whole slices when possible, and row strips when a slice is too large.
template <typename F>
void slabs(const Allocation& data, F&& transfer) {
    const auto width = data.extent.x;
    const auto height = data.extent.y;
    const auto depth = data.extent.z;
    const size_t pitch = alignTo(width * data.physical.bytes, 256);
    const size_t rows = std::min(height, stagingLimit / pitch);
    const size_t slices = std::min(depth, stagingLimit / (pitch * rows));
    for (size_t z = 0; z < depth; z += slices) {
        for (size_t y = 0; y < height; y += rows) {
            const size3_t dims{width, std::min(rows, height - y), std::min(slices, depth - z)};
            wgpu::TexelCopyTextureInfo region{};
            region.texture = data.texture;
            region.origin = {0, static_cast<uint32_t>(y), static_cast<uint32_t>(z)};
            const wgpu::TexelCopyBufferLayout layout{.bytesPerRow = static_cast<uint32_t>(pitch),
                                                     .rowsPerImage = static_cast<uint32_t>(dims.y)};
            transfer(region, nativeExtent(dims), layout, (z * height + y) * width, dims.y * dims.z);
        }
    }
}

// Padding is the fourth channel of an RGB texel, and at the end of each row.
// Zero the unused channel so that arbitrary RGB values round-trip bit for bit.
void copyRows(std::byte* dst, size_t dstStride, size_t dstPitch, const std::byte* src,
              size_t srcStride, size_t srcPitch, size_t width, size_t rows) {
    const size_t widthBytes = std::min(dstStride, srcStride);
    for (size_t row = 0; row < rows; ++row) {
        if (srcStride == dstStride) {
            std::memcpy(dst, src, width * widthBytes);
        } else {
            for (size_t x = 0; x < width; ++x) {
                std::memcpy(dst + x * dstStride, src + x * srcStride, widthBytes);
            }
        }
        dst += dstPitch;
        src += srcPitch;
    }
}

}  // namespace

TextureFormat textureFormat(const DataFormatBase& format, Kind kind) {
    using F = wgpu::TextureFormat;
    if (kind == Kind::Depth) {
        if (format.getId() != DataFormatId::Float32) {
            throw Exception("WebGPU depth layers require Float32");
        }
        return {F::Depth32Float, 4, "depth", false};
    }
    if (kind == Kind::Picking && format.getId() != DataFormatId::Vec4UInt8) {
        throw Exception("WebGPU picking layers require Vec4UInt8");
    }

    struct Formats {
        NumericType type;
        size_t bits;
        std::string_view sample;
        std::array<F, 3> formats;
    };
    using N = NumericType;
    static constexpr Formats formats[] = {
        {N::Float, 32, "f32", {F::R32Float, F::RG32Float, F::RGBA32Float}},
        {N::UnsignedInteger, 8, "f32", {F::R8Unorm, F::RG8Unorm, F::RGBA8Unorm}},
        {N::UnsignedInteger, 16, "u32", {F::R16Uint, F::RG16Uint, F::RGBA16Uint}},
        {N::UnsignedInteger, 32, "u32", {F::R32Uint, F::RG32Uint, F::RGBA32Uint}},
        {N::SignedInteger, 8, "i32", {F::R8Sint, F::RG8Sint, F::RGBA8Sint}},
        {N::SignedInteger, 16, "i32", {F::R16Sint, F::RG16Sint, F::RGBA16Sint}},
        {N::SignedInteger, 32, "i32", {F::R32Sint, F::RG32Sint, F::RGBA32Sint}},
    };
    const auto n = format.getComponents();
    for (const auto& row : formats) {
        if (format.getRank() <= 1 && n >= 1 && n <= 4 && format.getNumericType() == row.type &&
            format.getPrecision() == row.bits) {
            return {row.formats[std::min(n, size_t{3}) - 1], (n == 3 ? 4 : n) * row.bits / 8,
                    row.sample, row.bits == 32 || n >= 3};
        }
    }
    throw Exception(SourceContext{}, "WebGPU has no lossless texture format for {}",
                    format.getString());
}

Allocation::Allocation(Runtime& runtime, Kind kind, const DataFormatBase* format, size3_t extent)
    : Allocation(runtime.impl_, kind, format, extent) {}

Allocation::Allocation(std::shared_ptr<Device> device, Kind type, const DataFormatBase* dataFormat,
                       size3_t size)
    : state{std::move(device)}, kind{type}, format{dataFormat}, extent{size} {
    auto lock = state->acquire();
    const auto& limits = state->info;
    if (!format || !format->getSizeInBytes()) throw Exception("Missing WebGPU data format");
    const auto stride = format->getSizeInBytes();
    if (kind == Kind::Vertex || kind == Kind::Index) {
        if (extent.x > limits.maxBufferSize / stride) {
            throw Exception(SourceContext{}, "WebGPU buffer with {} elements exceeds {} bytes",
                            extent.x, limits.maxBufferSize);
        }
        logicalBytes = extent.x * stride;
        physicalBytes = std::max<size_t>(4, alignTo(logicalBytes, 4));
        wgpu::BufferDescriptor desc{};
        desc.label = "Inviwo WebGPU buffer";
        desc.size = physicalBytes;
        desc.usage = wgpu::BufferUsage::CopyDst | wgpu::BufferUsage::CopySrc |
                     wgpu::BufferUsage::Storage |
                     (kind == Kind::Index ? wgpu::BufferUsage::Index : wgpu::BufferUsage::Vertex);
        state->device.PushErrorScope(wgpu::ErrorFilter::Validation);
        buffer = state->device.CreateBuffer(&desc);
    } else {
        const auto limit =
            kind == Kind::Volume ? limits.maxTextureDimension3D : limits.maxTextureDimension2D;
        if (!extent.x || !extent.y || !extent.z || extent.x > limit || extent.y > limit ||
            extent.z > limit) {
            throw Exception(SourceContext{}, "Invalid WebGPU texture extent {} x {} x {}. Limit {}",
                            extent.x, extent.y, extent.z, limit);
        }
        physical = textureFormat(*format, kind);
        logicalBytes = extent.x * extent.y * extent.z * stride;
        physicalBytes = extent.x * extent.y * extent.z * physical.bytes;
        wgpu::TextureDescriptor desc{};
        desc.label = "Inviwo WebGPU texture";
        desc.size = nativeExtent(extent);
        desc.dimension =
            kind == Kind::Volume ? wgpu::TextureDimension::e3D : wgpu::TextureDimension::e2D;
        desc.format = physical.format;
        desc.usage = wgpu::TextureUsage::CopySrc | wgpu::TextureUsage::CopyDst |
                     wgpu::TextureUsage::TextureBinding;
        if (kind != Kind::Volume) desc.usage |= wgpu::TextureUsage::RenderAttachment;
        if (physical.storage) desc.usage |= wgpu::TextureUsage::StorageBinding;
        state->device.PushErrorScope(wgpu::ErrorFilter::Validation);
        texture = state->device.CreateTexture(&desc);
    }
    state->checkValidation("Allocate WebGPU representation");
    ++state->stats.allocations;
    const auto resident = state->residentBytes.fetch_add(physicalBytes) + physicalBytes;
    state->stats.peakResidentBytes = std::max(state->stats.peakResidentBytes, resident);
}

Allocation::~Allocation() { state->residentBytes.fetch_sub(physicalBytes); }

void Allocation::label(std::string_view name) {
    auto lock = state->acquire();
    source = name;
    if (buffer) buffer.SetLabel(name);
    if (texture) texture.SetLabel(name);
}

std::unique_ptr<Allocation> Allocation::resized(size3_t dimensions) const {
    auto dst = std::make_unique<Allocation>(state, kind, format, dimensions);
    if (!source.empty()) dst->label(source);
    return dst;
}

std::unique_ptr<Allocation> Allocation::clone() const {
    auto dst = resized(extent);
    copyTo(*dst);
    return dst;
}

void Allocation::copyTo(Allocation& dst) const {
    if (state != dst.state || kind != dst.kind || format != dst.format) {
        throw Exception("WebGPU copy requires compatible resources on the same device");
    }
    if (this == &dst) return;
    auto lock = state->acquire();
    if (texture && extent != dst.extent) {
        if (kind == Kind::Volume) throw Exception("Volume copies require matching dimensions");
        blit(*this, dst);
    } else {
        state->device.PushErrorScope(wgpu::ErrorFilter::Validation);
        auto encoder = state->device.CreateCommandEncoder();
        if (buffer) {
            encoder.CopyBufferToBuffer(buffer, 0, dst.buffer, 0,
                                       std::min(physicalBytes, dst.physicalBytes));
        } else {
            wgpu::TexelCopyTextureInfo from{};
            from.texture = texture;
            wgpu::TexelCopyTextureInfo to{};
            to.texture = dst.texture;
            const auto size = nativeExtent(extent);
            encoder.CopyTextureToTexture(&from, &to, &size);
        }
        state->submit(encoder, "Copy WebGPU representation");
    }
    ++state->stats.deviceCopies;
}

void Allocation::upload(std::span<const std::byte> bytes) {
    if (logicalBytes != bytes.size()) throw Exception("Incorrect WebGPU upload size");
    if (bytes.empty()) return;
    if (kind == Kind::Depth) {
        // A depth-writing render pass clamps values outside the viewport.
        // Reject inputs that would silently change an authoritative RAM copy.
        for (size_t i = 0; i < bytes.size(); i += sizeof(float)) {
            float value;
            std::memcpy(&value, bytes.data() + i, sizeof(value));
            if (!(value >= 0.0f && value <= 1.0f)) {
                throw Exception("WebGPU depth values must lie in [0, 1]");
            }
        }
        Allocation tmp{state, Kind::Layer, format, extent};
        tmp.upload(bytes);
        auto lock = state->acquire();
        blit(tmp, *this);
        return;
    }
    auto lock = state->acquire();
    if (buffer) {
        state->device.PushErrorScope(wgpu::ErrorFilter::Validation);
        const size_t aligned = logicalBytes - logicalBytes % 4;
        for (size_t offset = 0; offset < aligned; offset += stagingLimit) {
            const size_t count = std::min(stagingLimit, aligned - offset);
            state->queue.WriteBuffer(buffer, offset, bytes.data() + offset, count);
        }
        if (aligned != logicalBytes) {
            std::array<std::byte, 4> tail{};
            std::memcpy(tail.data(), bytes.data() + aligned, logicalBytes - aligned);
            state->queue.WriteBuffer(buffer, aligned, tail.data(), tail.size());
        }
        state->checkValidation("Upload WebGPU buffer");
    } else {
        std::vector<std::byte> packed;
        const size_t stride = format->getSizeInBytes();
        slabs(*this, [&](const auto& region, const auto& size, const auto& layout, size_t offset,
                         size_t rows) {
            const size_t count = layout.bytesPerRow * rows;
            packed.resize(count);
            copyRows(packed.data(), physical.bytes, layout.bytesPerRow,
                     bytes.data() + offset * stride, stride, extent.x * stride, extent.x, rows);
            state->device.PushErrorScope(wgpu::ErrorFilter::Validation);
            state->queue.WriteTexture(&region, packed.data(), count, &layout, &size);
            state->checkValidation("Upload WebGPU texture");
        });
    }
    ++state->stats.uploads;
    state->stats.uploadedBytes += logicalBytes;
}

void Allocation::readTexel(size3_t pos, std::span<std::byte> bytes) const {
    if (!texture || glm::any(glm::greaterThanEqual(pos, extent))) {
        throw Exception("WebGPU texel outside texture");
    }
    if (bytes.size() != format->getSizeInBytes()) throw Exception("Incorrect WebGPU texel size");
    auto lock = state->acquire();
    const bool depth = kind == Kind::Depth;
    // A single row and slice need no row pitch. Mapping requires a multiple
    // of four bytes. RGB occupies four physical channels in the texture.
    const size_t size = depth ? 8 : alignTo(physical.bytes, 4);
    auto staging = stagingBuffer(*state, size);
    using U = wgpu::BufferUsage;
    wgpu::ComputePipeline program;
    if (depth) {
        // Depth texture buffer copies must cover the entire subresource.
        program = computePipeline(*state, "Read WebGPU depth", R"(
            @group(0) @binding(0) var source: texture_depth_2d;
            @group(0) @binding(1) var<storage, read_write> query: vec2u;
            @compute @workgroup_size(1)
            fn main() {
                query.x = bitcast<u32>(textureLoad(source, query, 0));
            }
        )");
    }
    state->device.PushErrorScope(wgpu::ErrorFilter::Validation);
    auto encoder = state->device.CreateCommandEncoder();
    if (depth) {
        wgpu::BufferDescriptor desc{};
        desc.label = "Inviwo depth query";
        desc.size = size;
        desc.usage = U::CopyDst | U::CopySrc | U::Storage;
        auto query = state->device.CreateBuffer(&desc);
        const uvec2 coords{pos};
        state->queue.WriteBuffer(query, 0, &coords, sizeof(coords));
        std::array<wgpu::BindGroupEntry, 2> entries{};
        entries[0].binding = 0;
        entries[0].textureView = texture.CreateView();
        entries[1].binding = 1;
        entries[1].buffer = query;
        entries[1].size = size;
        wgpu::BindGroupDescriptor bind{};
        bind.layout = program.GetBindGroupLayout(0);
        bind.entryCount = entries.size();
        bind.entries = entries.data();
        auto pass = encoder.BeginComputePass();
        pass.SetPipeline(program);
        pass.SetBindGroup(0, state->device.CreateBindGroup(&bind));
        pass.DispatchWorkgroups(1);
        pass.End();
        encoder.CopyBufferToBuffer(query, 0, staging, 0, size);
    } else {
        wgpu::TexelCopyTextureInfo from{};
        from.texture = texture;
        from.origin = {static_cast<uint32_t>(pos.x), static_cast<uint32_t>(pos.y),
                       static_cast<uint32_t>(pos.z)};
        wgpu::TexelCopyBufferInfo to{};
        to.buffer = staging;
        constexpr wgpu::Extent3D texel{1, 1, 1};
        encoder.CopyTextureToBuffer(&from, &to, &texel);
    }
    state->submit(encoder, "Read WebGPU texel");
    std::memcpy(bytes.data(), state->map(staging, size), bytes.size());
    staging.Unmap();
    if (kind == Kind::Volume) {
        ++state->stats.voxelReadbacks;
        state->stats.voxelBytes += bytes.size();
    } else {
        ++state->stats.pixelReadbacks;
    }
}

void Allocation::download(std::span<std::byte> bytes) const {
    if (logicalBytes != bytes.size()) throw Exception("Incorrect WebGPU download size");
    if (bytes.empty()) return;
    if (kind == Kind::Depth) {
        Allocation tmp{state, Kind::Layer, format, extent};
        {
            auto lock = state->acquire();
            blit(*this, tmp);
        }
        tmp.download(bytes);
        return;
    }
    auto lock = state->acquire();
    if (buffer) {
        for (size_t offset = 0; offset < physicalBytes; offset += stagingLimit) {
            const size_t count = std::min(stagingLimit, physicalBytes - offset);
            auto staging = stagingBuffer(*state, count);
            state->device.PushErrorScope(wgpu::ErrorFilter::Validation);
            auto encoder = state->device.CreateCommandEncoder();
            encoder.CopyBufferToBuffer(buffer, offset, staging, 0, count);
            state->submit(encoder, "Read WebGPU buffer");
            std::memcpy(bytes.data() + offset, state->map(staging, count),
                        std::min(count, logicalBytes - offset));
            staging.Unmap();
        }
    } else {
        const size_t stride = format->getSizeInBytes();
        slabs(*this, [&](const auto& region, const auto& size, const auto& layout, size_t offset,
                         size_t rows) {
            const size_t count = layout.bytesPerRow * rows;
            wgpu::TexelCopyBufferInfo dst{};
            dst.buffer = stagingBuffer(*state, count);
            dst.layout = layout;
            state->device.PushErrorScope(wgpu::ErrorFilter::Validation);
            auto encoder = state->device.CreateCommandEncoder();
            encoder.CopyTextureToBuffer(&region, &dst, &size);
            state->submit(encoder, "Read WebGPU texture");
            copyRows(bytes.data() + offset * stride, stride, extent.x * stride,
                     state->map(dst.buffer, count), physical.bytes, layout.bytesPerRow, extent.x,
                     rows);
            dst.buffer.Unmap();
        });
    }
    ++state->stats.downloads;
    state->stats.downloadedBytes += logicalBytes;
}

}  // namespace inviwo::webgpu
