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

#include <inviwo/webgpu/webgpuruntime.h>

#include <inviwo/core/util/exception.h>

#include "device.h"

#include <fmt/format.h>

#include <cstring>
#include <mutex>
#include <utility>

namespace inviwo::webgpu {

namespace {

#ifndef __EMSCRIPTEN__
wgpu::BackendType backendType(Backend backend) {
    switch (backend) {
        case Backend::Automatic: return wgpu::BackendType::Undefined;
        case Backend::Metal:     return wgpu::BackendType::Metal;
        case Backend::Vulkan:    return wgpu::BackendType::Vulkan;
        case Backend::D3D12:     return wgpu::BackendType::D3D12;
    }
    throw Exception("Unknown WebGPU backend");
}
#endif

std::string_view backendName(wgpu::BackendType backend) {
    switch (backend) {
        case wgpu::BackendType::Metal:     return "Metal";
        case wgpu::BackendType::Vulkan:    return "Vulkan";
        case wgpu::BackendType::D3D12:     return "D3D12";
        case wgpu::BackendType::D3D11:     return "D3D11";
        case wgpu::BackendType::OpenGL:    return "OpenGL";
        case wgpu::BackendType::OpenGLES:  return "OpenGLES";
        case wgpu::BackendType::WebGPU:    return "WebGPU";
        case wgpu::BackendType::Null:      return "Null";
        case wgpu::BackendType::Undefined: return "Automatic";
    }
    return "Unknown";
}

std::string_view errorName(wgpu::ErrorType type) {
    switch (type) {
        case wgpu::ErrorType::Validation:  return "validation";
        case wgpu::ErrorType::OutOfMemory: return "out of memory";
        case wgpu::ErrorType::Internal:    return "internal";
        default:                           return "unknown";
    }
}

#ifdef __EMSCRIPTEN__
// ProcessEvents runs these callbacks on the browser thread. A pending request
// must neither keep a discarded runtime alive nor throw through the JS callback.
template <typename RequestStatus, typename Handle>
auto onRequest(Device& state, void (Device::*next)(Handle), std::string_view operation) {
    return [weak = state.weak_from_this(), next, operation](RequestStatus status, Handle value,
                                                            wgpu::StringView message) {
        const auto self = weak.lock();
        if (!self || self->info.status != Status::Initializing) return;
        if (status != RequestStatus::Success || !value) {
            self->info.status = Status::Unavailable;
            self->info.message =
                fmt::format("WebGPU {} failed. {}", operation, std::string_view{message});
            return;
        }
        try {
            ((*self).*next)(std::move(value));
        } catch (const std::exception& e) {
            self->info.status = Status::Error;
            self->info.message = e.what();
        }
    };
}
#else
// WaitAnyOnly callbacks may be cancelled during teardown after a timeout. They
// own their result and never borrow the calling stack or the runtime.
constexpr auto callbackMode = wgpu::CallbackMode::WaitAnyOnly;

template <typename RequestStatus, typename Handle>
struct RequestResult {
    RequestStatus status{};
    Handle value;
    std::string message;
};

template <typename RequestStatus, typename Handle>
auto onRequest(std::shared_ptr<RequestResult<RequestStatus, Handle>> result) {
    return [result](RequestStatus status, Handle value, wgpu::StringView message) {
        result->status = status;
        result->value = std::move(value);
        result->message = std::string_view{message};
    };
}
#endif

}  // namespace

std::unique_lock<std::mutex> Device::acquire() {
    std::unique_lock lock{mutex};
    processEvents();
    if (info.status != Status::Ready) throw Exception(info.message);
    return lock;
}

void Device::processEvents() {
    if (instance) instance.ProcessEvents();
    std::scoped_lock lock{diagnostics.mutex};
    if (!diagnostics.lost.empty()) {
        info.status = Status::Lost;
        info.message = diagnostics.lost;
    } else if (!diagnostics.error.empty()) {
        info.status = Status::Error;
        info.message = diagnostics.error;
    }
}

#ifndef __EMSCRIPTEN__
void Device::wait(wgpu::Future future, std::string_view operation) {
    constexpr std::uint64_t timeoutNs = 30'000'000'000;
    ++stats.waits;
    const auto status = instance.WaitAny(future, timeoutNs);
    processEvents();
    if (info.status == Status::Lost || info.status == Status::Error) {
        throw Exception(info.message);
    }
    if (status != wgpu::WaitStatus::Success) {
        info.status = Status::Error;
        info.message =
            fmt::format("WebGPU {} {}", operation,
                        status == wgpu::WaitStatus::TimedOut ? "timed out" : "wait failed");
        throw Exception(info.message);
    }
}
#endif

void Device::initialize(Backend backend) {
#ifdef __EMSCRIPTEN__
    if (backend != Backend::Automatic) throw Exception("The browser selects the WebGPU backend");
    instance = wgpu::CreateInstance();
    if (!instance) throw Exception("Could not create the WebGPU instance");
    info.status = Status::Initializing;
    instance.RequestAdapter(
        nullptr, wgpu::CallbackMode::AllowProcessEvents,
        onRequest<wgpu::RequestAdapterStatus>(*this, &Device::requestDevice, "adapter request"));
#else
    constexpr auto timedWait = wgpu::InstanceFeatureName::TimedWaitAny;
    if (!wgpu::HasInstanceFeature(timedWait)) {
        throw Exception("Native WebGPU requires timed WaitAny support");
    }
    wgpu::InstanceDescriptor instanceDesc{};
    instanceDesc.requiredFeatureCount = 1;
    instanceDesc.requiredFeatures = &timedWait;
    instance = wgpu::CreateInstance(&instanceDesc);
    if (!instance) throw Exception("Could not create the WebGPU instance");

    wgpu::RequestAdapterOptions options{};
    options.backendType = backendType(backend);
    auto adapterResult =
        std::make_shared<RequestResult<wgpu::RequestAdapterStatus, wgpu::Adapter>>();
    wait(instance.RequestAdapter(&options, callbackMode, onRequest(adapterResult)),
         "adapter request");
    if (adapterResult->status == wgpu::RequestAdapterStatus::Unavailable) {
        info.message = fmt::format("No WebGPU adapter available for {}. {}",
                                   backendName(options.backendType), adapterResult->message);
        return;
    }
    if (adapterResult->status != wgpu::RequestAdapterStatus::Success || !adapterResult->value) {
        throw Exception(SourceContext{}, "WebGPU adapter request failed. {}",
                        adapterResult->message);
    }

    requestDevice(std::move(adapterResult->value));
#endif
}

void Device::requestDevice(wgpu::Adapter selected) {
    adapter = std::move(selected);
    wgpu::AdapterInfo adapterInfo{};
    if (adapter.GetInfo(&adapterInfo) != wgpu::Status::Success) {
        throw Exception("Could not query WebGPU adapter information");
    }
    info.backend = backendName(adapterInfo.backendType);
    if (adapterInfo.backendType == wgpu::BackendType::Null) {
        info.status = Status::Unavailable;
        info.message = "Dawn's null backend cannot execute WebGPU workloads";
        return;
    }
    info.adapter = std::string_view{adapterInfo.device};
    info.vendor = std::string_view{adapterInfo.vendor};
    info.adapterFloat32Filterable = adapter.HasFeature(wgpu::FeatureName::Float32Filterable);

    wgpu::DeviceDescriptor desc{};
    desc.label = "Inviwo WebGPU device";
    desc.SetDeviceLostCallback(
        wgpu::CallbackMode::AllowProcessEvents,
        [](const wgpu::Device&, wgpu::DeviceLostReason reason, wgpu::StringView message,
           Diagnostics* state) {
            if (reason == wgpu::DeviceLostReason::Unknown) {
                std::scoped_lock lock{state->mutex};
                state->lost = fmt::format("WebGPU device lost. {}", std::string_view{message});
            }
        },
        &diagnostics);
    desc.SetUncapturedErrorCallback(
        [](const wgpu::Device&, wgpu::ErrorType type, wgpu::StringView message,
           Diagnostics* state) {
            std::scoped_lock lock{state->mutex};
            state->error = fmt::format("Uncaptured WebGPU error ({}). {}", errorName(type),
                                       std::string_view{message});
        },
        &diagnostics);
#ifdef __EMSCRIPTEN__
    adapter.RequestDevice(
        &desc, wgpu::CallbackMode::AllowProcessEvents,
        onRequest<wgpu::RequestDeviceStatus>(*this, &Device::setDevice, "device request"));
#else
    auto deviceResult = std::make_shared<RequestResult<wgpu::RequestDeviceStatus, wgpu::Device>>();
    wait(adapter.RequestDevice(&desc, callbackMode, onRequest(deviceResult)), "device request");
    if (deviceResult->status != wgpu::RequestDeviceStatus::Success || !deviceResult->value) {
        throw Exception(SourceContext{}, "WebGPU device request failed. {}", deviceResult->message);
    }
    setDevice(std::move(deviceResult->value));
#endif
}

void Device::setDevice(wgpu::Device created) {
    device = std::move(created);
    queue = device.GetQueue();
    if (!queue) throw Exception("Could not obtain the WebGPU queue");

    wgpu::Limits limits{};
    if (device.GetLimits(&limits) != wgpu::Status::Success) {
        throw Exception("Could not query WebGPU device limits");
    }
    info.deviceFloat32Filterable = device.HasFeature(wgpu::FeatureName::Float32Filterable);
    info.maxBufferSize = limits.maxBufferSize;
    info.maxStorageBufferBindingSize = limits.maxStorageBufferBindingSize;
    info.maxTextureDimension2D = limits.maxTextureDimension2D;
    info.maxTextureDimension3D = limits.maxTextureDimension3D;
    info.maxComputeInvocationsPerWorkgroup = limits.maxComputeInvocationsPerWorkgroup;
    info.maxComputeWorkgroupsPerDimension = limits.maxComputeWorkgroupsPerDimension;
    info.minStorageBufferOffsetAlignment = limits.minStorageBufferOffsetAlignment;
    info.minUniformBufferOffsetAlignment = limits.minUniformBufferOffsetAlignment;
    info.maxSampledTexturesPerShaderStage = limits.maxSampledTexturesPerShaderStage;
    info.maxStorageBuffersPerShaderStage = limits.maxStorageBuffersPerShaderStage;
    info.maxStorageTexturesPerShaderStage = limits.maxStorageTexturesPerShaderStage;
    info.maxVertexBuffers = limits.maxVertexBuffers;
    info.maxColorAttachments = limits.maxColorAttachments;
    info.maxColorAttachmentBytesPerSample = limits.maxColorAttachmentBytesPerSample;
    info.status = Status::Ready;
}

void Device::checkValidation(std::string_view operation) {
#ifdef __EMSCRIPTEN__
    device.PopErrorScope(
        wgpu::CallbackMode::AllowProcessEvents,
        [weak = weak_from_this(), label = std::string{operation}](
            wgpu::PopErrorScopeStatus status, wgpu::ErrorType type, wgpu::StringView message) {
            if (status == wgpu::PopErrorScopeStatus::Success && type == wgpu::ErrorType::NoError)
                return;
            if (auto self = weak.lock()) {
                std::scoped_lock lock{self->diagnostics.mutex};
                if (self->diagnostics.error.empty()) {
                    self->diagnostics.error = fmt::format("WebGPU validation failed in {}. {}",
                                                          label, std::string_view{message});
                }
            }
        });
#else
    auto error = std::make_shared<std::string>();
    wait(device.PopErrorScope(callbackMode,
                              [error](wgpu::PopErrorScopeStatus status, wgpu::ErrorType type,
                                      wgpu::StringView message) {
                                  if (status != wgpu::PopErrorScopeStatus::Success ||
                                      type != wgpu::ErrorType::NoError) {
                                      *error = fmt::format("WebGPU validation failed. {}",
                                                           std::string_view{message});
                                  }
                              }),
         operation);
    if (!error->empty()) throw Exception(SourceContext{}, "{}. {}", operation, *error);
#endif
}

void Device::dispatch(std::string_view wgsl, std::span<std::byte> data, std::uint32_t workgroups) {
    const auto size = data.size_bytes();
    if (size == 0 || size % 4 != 0 || size > info.maxBufferSize ||
        size > info.maxStorageBufferBindingSize) {
        throw Exception(SourceContext{}, "Invalid WebGPU storage buffer size of {} bytes", size);
    }
    if (workgroups == 0 || workgroups > info.maxComputeWorkgroupsPerDimension) {
        throw Exception(SourceContext{}, "Invalid WebGPU workgroup count of {}", workgroups);
    }

    device.PushErrorScope(wgpu::ErrorFilter::Validation);
    wgpu::ShaderSourceWGSL source{};
    source.code = wgsl;
    wgpu::ShaderModuleDescriptor shaderDesc{};
    shaderDesc.label = "Inviwo buffer compute shader";
    shaderDesc.nextInChain = &source;
    wgpu::ComputePipelineDescriptor pipelineDesc{};
    pipelineDesc.label = "Inviwo buffer compute pipeline";
    pipelineDesc.compute.module = device.CreateShaderModule(&shaderDesc);
    pipelineDesc.compute.entryPoint = "main";
    auto pipeline = device.CreateComputePipeline(&pipelineDesc);
    checkValidation("Compile compute pipeline");

    device.PushErrorScope(wgpu::ErrorFilter::Validation);
    wgpu::BufferDescriptor storageDesc{};
    storageDesc.label = "Inviwo compute storage";
    storageDesc.size = size;
    storageDesc.usage =
        wgpu::BufferUsage::Storage | wgpu::BufferUsage::CopySrc | wgpu::BufferUsage::CopyDst;
    auto storage = device.CreateBuffer(&storageDesc);
    wgpu::BufferDescriptor readbackDesc{};
    readbackDesc.label = "Inviwo compute readback";
    readbackDesc.size = size;
    readbackDesc.usage = wgpu::BufferUsage::MapRead | wgpu::BufferUsage::CopyDst;
    auto readback = device.CreateBuffer(&readbackDesc);

    wgpu::BindGroupEntry entry{};
    entry.binding = 0;
    entry.buffer = storage;
    entry.size = size;
    wgpu::BindGroupDescriptor bindDesc{};
    bindDesc.label = "Inviwo compute bindings";
    bindDesc.layout = pipeline.GetBindGroupLayout(0);
    bindDesc.entryCount = 1;
    bindDesc.entries = &entry;
    auto bindings = device.CreateBindGroup(&bindDesc);

    queue.WriteBuffer(storage, 0, data.data(), size);
    auto encoder = device.CreateCommandEncoder();
    wgpu::ComputePassDescriptor passDesc{};
    passDesc.label = "Inviwo buffer compute pass";
    auto pass = encoder.BeginComputePass(&passDesc);
    pass.SetPipeline(pipeline);
    pass.SetBindGroup(0, bindings);
    pass.DispatchWorkgroups(workgroups);
    pass.End();
    encoder.CopyBufferToBuffer(storage, 0, readback, 0, size);
    submit(encoder, "Submit compute pass");
    std::memcpy(data.data(), map(readback, size), size);
    readback.Unmap();
}

void Device::submit(const wgpu::CommandEncoder& encoder, std::string_view operation) {
    auto command = encoder.Finish();
    queue.Submit(1, &command);
    checkValidation(operation);
}

const std::byte* Device::map(const wgpu::Buffer& readback, size_t size) {
#ifdef __EMSCRIPTEN__
    throw Exception("Synchronous WebGPU readback is unavailable in the browser");
#else
    ++stats.mappings;

    auto error = std::make_shared<std::string>();
    wait(readback.MapAsync(wgpu::MapMode::Read, 0, size, callbackMode,
                           [error](wgpu::MapAsyncStatus status, wgpu::StringView message) {
                               if (status != wgpu::MapAsyncStatus::Success) {
                                   *error = fmt::format("WebGPU readback failed. {}",
                                                        std::string_view{message});
                               }
                           }),
         "buffer mapping");
    if (!error->empty()) throw Exception(*error);
    const auto* mapped = readback.GetConstMappedRange(0, size);
    if (!mapped) throw Exception("WebGPU returned an empty mapped range");
    return static_cast<const std::byte*>(mapped);
#endif
}

Runtime::Runtime(Backend backend) : impl_{std::make_shared<Device>()} {
    try {
        impl_->initialize(backend);
    } catch (const Exception& e) {
        if (impl_->info.status != Status::Lost) impl_->info.status = Status::Error;
        impl_->info.message = e.what();
    }
}

Runtime::~Runtime() = default;

DeviceInfo Runtime::info() const {
    std::scoped_lock lock{impl_->mutex};
    impl_->processEvents();
    return impl_->info;
}

TransferStats Runtime::transferStats() const {
    std::scoped_lock lock{impl_->mutex};
    auto stats = impl_->stats;
    stats.residentBytes = impl_->residentBytes.load();
    return stats;
}

void Runtime::dispatch(std::string_view wgsl, std::span<std::byte> data, std::uint32_t workgroups) {
    auto lock = impl_->acquire();
    impl_->dispatch(wgsl, data, workgroups);
}

}  // namespace inviwo::webgpu
