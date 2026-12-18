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

#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <string_view>

namespace inviwo::webgpu {

struct Device;
struct Allocation;

/** Counts logical representation transfers. Byte counts exclude transfer padding. */
struct TransferStats {
    std::uint64_t uploads = 0;
    std::uint64_t downloads = 0;
    std::uint64_t uploadedBytes = 0;
    std::uint64_t downloadedBytes = 0;
    std::uint64_t deviceCopies = 0;
    std::uint64_t allocations = 0;
    std::uint64_t residentBytes = 0;
    std::uint64_t peakResidentBytes = 0;
    std::uint64_t stagingBytes = 0;
    std::uint64_t mappings = 0;
    std::uint64_t waits = 0;
    std::uint64_t computePipelines = 0;
    std::uint64_t dispatches = 0;
    std::uint64_t rangeReadbacks = 0;
    std::uint64_t rangeBytes = 0;
    std::uint64_t renderPipelines = 0;
    std::uint64_t renderPasses = 0;
    std::uint64_t pixelReadbacks = 0;
    std::uint64_t voxelReadbacks = 0;
    std::uint64_t voxelBytes = 0;
    std::uint64_t surfaceConfigurations = 0;
    std::uint64_t presentations = 0;
};

enum class Backend { Automatic, Metal, Vulkan, D3D12 };
enum class Status { Ready, Unavailable, Error, Lost, Initializing };

/** A snapshot of the selected adapter and the limits granted to this device. */
struct DeviceInfo {
    Status status = Status::Unavailable;
    std::string message;
    std::string adapter;
    std::string vendor;
    std::string backend;
    bool adapterFloat32Filterable = false;
    bool deviceFloat32Filterable = false;
    std::uint64_t maxBufferSize = 0;
    std::uint64_t maxStorageBufferBindingSize = 0;
    std::uint32_t maxTextureDimension2D = 0;
    std::uint32_t maxTextureDimension3D = 0;
    std::uint32_t maxComputeInvocationsPerWorkgroup = 0;
    std::uint32_t maxComputeWorkgroupsPerDimension = 0;
    std::uint32_t minStorageBufferOffsetAlignment = 0;
    std::uint32_t minUniformBufferOffsetAlignment = 0;
    std::uint32_t maxSampledTexturesPerShaderStage = 0;
    std::uint32_t maxStorageBuffersPerShaderStage = 0;
    std::uint32_t maxStorageTexturesPerShaderStage = 0;
    std::uint32_t maxVertexBuffers = 0;
    std::uint32_t maxColorAttachments = 0;
    std::uint32_t maxColorAttachmentBytesPerSample = 0;
};

/**
 * Owns one WebGPU instance, device and queue. Native initialization is synchronous.
 * In the browser, call info() from the event loop to advance initialization and
 * deliver validation errors. Wait for Ready before evaluating a network.
 */
class IVW_MODULE_WEBGPU_API Runtime {
public:
    explicit Runtime(Backend backend = Backend::Automatic);
    Runtime(const Runtime&) = delete;
    Runtime& operator=(const Runtime&) = delete;
    ~Runtime();

    DeviceInfo info() const;
    TransferStats transferStats() const;

    /**
     * Run a WGSL compute entry point named main with (workgroups, 1, 1) groups.
     * Its single read-write storage buffer is at group 0, binding 0. The byte
     * count must be nonzero and divisible by four. The caller supplies the WGSL
     * layout and bounds checks. Only replace data after successful readback.
     * Throws inviwo::Exception on failure or when synchronous readback is unavailable.
     */
    void dispatch(std::string_view wgsl, std::span<std::byte> data, std::uint32_t workgroups);

private:
    friend struct Allocation;
    friend class Surface;
    std::shared_ptr<Device> impl_;
};

}  // namespace inviwo::webgpu
