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

#include <inviwo/webgpu/webgpuruntime.h>

#include <warn/push>
#include <warn/ignore/all>
#include <webgpu/webgpu_cpp.h>
#include <warn/pop>

#include <atomic>
#include <mutex>
#include <unordered_map>

namespace inviwo::webgpu {

struct Diagnostics {
    std::mutex mutex;
    std::string lost;
    std::string error;
};

// One state per device. Resources keep their creating device alive.
// Device callbacks take a separate lock and outlive no diagnostic storage.
struct Device : std::enable_shared_from_this<Device> {
    std::mutex mutex;
    DeviceInfo info;
    TransferStats stats;
    std::atomic_uint64_t residentBytes{0};
    Diagnostics diagnostics;
    wgpu::Instance instance;
    wgpu::Adapter adapter;
    wgpu::Device device;
    wgpu::Queue queue;
    wgpu::Buffer staging;
    std::unordered_map<std::string, wgpu::ComputePipeline> computePipelines;
    std::unordered_map<std::string, wgpu::RenderPipeline> renderPipelines;

    void initialize(Backend backend);
    void requestDevice(wgpu::Adapter selected);
    void setDevice(wgpu::Device created);
    void processEvents();
    std::unique_lock<std::mutex> acquire();
    void wait(wgpu::Future future, std::string_view operation);
    void checkValidation(std::string_view operation);
    void submit(const wgpu::CommandEncoder& encoder, std::string_view operation);
    const std::byte* map(const wgpu::Buffer& buffer, size_t size);
    void dispatch(std::string_view wgsl, std::span<std::byte> data, std::uint32_t workgroups);
};

wgpu::ComputePipeline computePipeline(Device& state, std::string_view label,
                                      const std::string& code);

struct Draw;
wgpu::RenderPipeline renderPipeline(Device& state, wgpu::TextureFormat format, bool hasDepth,
                                    bool hasPicking, const Draw& draw);

}  // namespace inviwo::webgpu
