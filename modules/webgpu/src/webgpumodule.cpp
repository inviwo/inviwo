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

#include <inviwo/webgpu/webgpumodule.h>
#include <inviwo/webgpu/canvasprocessorwebgpu.h>
#include <inviwo/webgpu/webgpucapabilities.h>
#include <inviwo/webgpu/webgpuruntime.h>
#include <inviwo/webgpu/webgpusettings.h>

#include <inviwo/core/util/logcentral.h>

#include <memory>
#include <utility>

namespace inviwo {

WebGPUSettings::WebGPUSettings(InviwoApplication* app)
    : Settings("WebGPU", app)
    , backend_{"backend",
               "Backend (restart required)",
               {{"automatic", "Automatic", webgpu::Backend::Automatic},
                {"metal", "Metal", webgpu::Backend::Metal},
                {"vulkan", "Vulkan", webgpu::Backend::Vulkan},
                {"d3d12", "Direct3D 12", webgpu::Backend::D3D12}}} {
    addProperty(backend_);
    load();
}

WebGPUCapabilities::WebGPUCapabilities(const webgpu::Runtime& runtime) : runtime_{runtime} {}

void WebGPUCapabilities::retrieveStaticInfo() {
    // The runtime queries adapter and device information during initialization.
}

webgpu::DeviceInfo WebGPUCapabilities::info() const { return runtime_.info(); }

void WebGPUCapabilities::printInfo() {
    const auto device = info();
    if (device.status == webgpu::Status::Initializing) return;
    if (device.status != webgpu::Status::Ready) {
        log::warn("WebGPU unavailable. {}", device.message);
        return;
    }
    log::info(
        "WebGPU on {} ({}), {}. Device limits in bytes for buffers {} and "
        "storage bindings {}. Texture dimensions 2D {} and 3D {}. "
        "Compute invocations per workgroup {}. Float32 filtering supported {}, enabled {}.",
        device.adapter, device.vendor, device.backend, device.maxBufferSize,
        device.maxStorageBufferBindingSize, device.maxTextureDimension2D,
        device.maxTextureDimension3D, device.maxComputeInvocationsPerWorkgroup,
        device.adapterFloat32Filterable, device.deviceFloat32Filterable);
}

const ProcessorInfo CanvasProcessorWebGPU::processorInfo_{
    "org.inviwo.webgpu.Canvas",
    "Canvas (WebGPU)",
    "Data Output",
    CodeState::Experimental,
    Tag{"WebGPU"},
    "Display or save an image layer. Native macOS presentation requires WebGPUQt."_help};

WebGPUModule::WebGPUModule(InviwoApplication* app) : InviwoModule(app, "WebGPU") {
    auto settings = std::make_unique<WebGPUSettings>(app);
    runtime_ = std::make_unique<webgpu::Runtime>(settings->backend_.get());
    registerSettings(std::move(settings));
    registerCapabilities(std::make_unique<WebGPUCapabilities>(*runtime_));
    registerRepresentations();
    registerProcessor<CanvasProcessorWebGPU>();
}

WebGPUModule::~WebGPUModule() = default;

webgpu::Runtime& WebGPUModule::getRuntime() const { return *runtime_; }

}  // namespace inviwo
