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

#include <inviwo/webgpu/rendering/surface.h>
#include <inviwo/webgpu/rendering/renderpass.h>
#include <inviwo/webgpu/image/layerwebgpu.h>

#include "allocation.h"

#include <inviwo/core/util/exception.h>
#include <fmt/format.h>

#include <algorithm>
#include <array>
#include <span>
#include <string>

namespace inviwo::webgpu {

namespace {

// Surface rows start at the top. All intermediate Inviwo textures start at the bottom.
std::string displayShader(const LayerWebGPU& layer) {
    const auto& src = layer.resource();
    std::string source = R"(
        struct Params {
            viewport: vec2f,
            scale: f32,
            offset: f32,
            channels: vec4u,
        }
        @group(0) @binding(0) var<uniform> params: Params;
    )";
    if (src.kind == Kind::Depth) {
        source += R"(
            @group(0) @binding(1) var image: texture_depth_2d;
            fn load(p: vec2i) -> vec4f {
                return vec4f(vec3f(textureLoad(image, p, 0)), 1.0);
            }
        )";
    } else {
        source += fmt::format("@group(0) @binding(1) var image: texture_2d<{}>;",
                              src.physical.sampleType);
        source += R"(
            fn load(p: vec2i) -> vec4f {
                let v = vec4f(textureLoad(image, p, 0)) * params.scale + params.offset;
                let values = array(v.r,v.g,v.b,v.a,0.0,1.0);
                let ch = params.channels;
                return vec4f(values[ch.r],values[ch.g],values[ch.b],values[ch.a]);
            }
        )";
    }
    source += R"(
        @fragment fn fragment(@builtin(position) pos: vec4f) -> @location(0) vec4f {
            let uv = pos.xy / params.viewport;
            let size = vec2i(textureDimensions(image));
            let p = min(vec2i(vec2f(uv.x,1.0-uv.y) * vec2f(size)),size-1);
            return vec4f(load(p).rgb,1.0);
        }
    )";
    return source;
}

struct alignas(16) Params {
    vec2 viewport;
    float scale;
    float offset;
    uvec4 channels;
};

Params displayParameters(const LayerWebGPU& layer, size2_t dimensions) {
    const auto* format = layer.getDataFormat();
    const auto swizzle = layer.getSwizzleMask();
    Params params{vec2{dimensions}, 1, 0, {}};
    for (size_t i = 0; i < 4; ++i) {
        auto c = static_cast<uint32_t>(swizzle[i]);
        if (c < 4 && c >= format->getComponents()) c = c == 3 ? 5 : 4;
        params.channels[i] = c;
    }
    const auto sample = layer.resource().physical.sampleType;
    if (sample == "i32" || sample == "u32") {
        params.scale = static_cast<float>(1.0 / (format->getMax() - format->getLowest()));
        params.offset = static_cast<float>(-format->getLowest() * params.scale);
    }
    return params;
}

}  // namespace

struct Surface::Impl {
    std::shared_ptr<Device> state;
#ifdef __EMSCRIPTEN__
    std::string canvasSelector;
#else
    void* metalLayer;
#endif
    wgpu::Surface surface;
    wgpu::SurfaceConfiguration config{};
    size2_t size{0};

    void configure(size2_t dimensions) {
        if (!surface) {
#ifdef __EMSCRIPTEN__
            wgpu::EmscriptenSurfaceSourceCanvasHTMLSelector source{};
            source.selector = std::string_view{canvasSelector};
#else
            wgpu::SurfaceSourceMetalLayer source{};
            source.layer = metalLayer;
#endif
            wgpu::SurfaceDescriptor desc{};
            desc.label = "Inviwo WebGPU surface";
            desc.nextInChain = &source;
            auto newSurface = state->instance.CreateSurface(&desc);
            wgpu::SurfaceCapabilities caps{};
            if (!newSurface ||
                newSurface.GetCapabilities(state->adapter, &caps) != wgpu::Status::Success) {
                throw Exception("The WebGPU adapter cannot present on this surface");
            }
            const auto formats = std::span{caps.formats, caps.formatCount};
            const auto modes = std::span{caps.presentModes, caps.presentModeCount};
            if (!std::ranges::contains(modes, wgpu::PresentMode::Fifo)) {
                throw Exception("WebGPU surface lacks FIFO presentation");
            }
            config.device = state->device;
            config.presentMode = wgpu::PresentMode::Fifo;
            if (std::ranges::contains(formats, wgpu::TextureFormat::BGRA8Unorm)) {
                config.format = wgpu::TextureFormat::BGRA8Unorm;
            } else if (std::ranges::contains(formats, wgpu::TextureFormat::RGBA8Unorm)) {
                config.format = wgpu::TextureFormat::RGBA8Unorm;
            } else {
                throw Exception("WebGPU surface lacks an RGBA8 or BGRA8 presentation format");
            }
            surface = std::move(newSurface);
        }
        if (size == dimensions) return;
        if (dimensions.x > state->info.maxTextureDimension2D ||
            dimensions.y > state->info.maxTextureDimension2D) {
            throw Exception("WebGPU canvas exceeds the device's texture limit");
        }
        config.width = static_cast<uint32_t>(dimensions.x);
        config.height = static_cast<uint32_t>(dimensions.y);
        state->device.PushErrorScope(wgpu::ErrorFilter::Validation);
        surface.Configure(&config);
        state->checkValidation("Configure WebGPU surface");
        size = dimensions;
        ++state->stats.surfaceConfigurations;
    }
};

#ifdef __EMSCRIPTEN__
Surface::Surface(Runtime& runtime, std::string_view canvasSelector)
    : impl_{std::make_unique<Impl>(runtime.impl_, std::string{canvasSelector})} {
    if (canvasSelector.empty()) throw Exception("Missing WebGPU canvas selector");
}
#else
Surface::Surface(Runtime& runtime, void* metalLayer)
    : impl_{std::make_unique<Impl>(runtime.impl_, metalLayer)} {
    if (!metalLayer) throw Exception("Missing CAMetalLayer");
}
#endif

Surface::~Surface() {
    if (impl_->surface) impl_->surface.Unconfigure();
}

bool Surface::present(const LayerWebGPU* layer, size2_t dimensions) {
    if (!dimensions.x || !dimensions.y) return false;
    auto& state = *impl_->state;
    auto lock = state.acquire();
    if (layer && layer->resource().state != impl_->state)
        throw Exception("WebGPU canvas device mismatch");
    impl_->configure(dimensions);
    constexpr std::string_view label = "Present Inviwo WebGPU canvas";
    wgpu::RenderPipeline program;
    if (layer) {
        const auto shader = displayShader(*layer);
        program = renderPipeline(state, impl_->config.format, false, false,
                                 {.label = label, .shader = shader});
    }

    wgpu::SurfaceTexture frame{};
    impl_->surface.GetCurrentTexture(&frame);
    using enum wgpu::SurfaceGetCurrentTextureStatus;
    switch (frame.status) {
        case SuccessOptimal:    break;
        case SuccessSuboptimal: impl_->size = size2_t{0}; break;
        case Timeout:           return false;
        case Outdated:          impl_->size = size2_t{0}; return false;
        case Lost:
            impl_->surface = nullptr;
            impl_->size = size2_t{0};
            return false;
        default: throw Exception("WebGPU surface acquisition failed");
    }

    state.device.PushErrorScope(wgpu::ErrorFilter::Validation);
    wgpu::RenderPassColorAttachment color{};
    color.view = frame.texture.CreateView();
    color.loadOp = wgpu::LoadOp::Clear;
    color.clearValue = {0, 0, 0, 1};
    color.storeOp = wgpu::StoreOp::Store;
    wgpu::RenderPassDescriptor passDesc{};
    passDesc.label = label;
    passDesc.colorAttachmentCount = 1;
    passDesc.colorAttachments = &color;
    auto encoder = state.device.CreateCommandEncoder();
    auto pass = encoder.BeginRenderPass(&passDesc);
    if (layer) {
        const auto params = displayParameters(*layer, dimensions);
        static_assert(sizeof(params) == 32);
        wgpu::BufferDescriptor desc{};
        desc.label = label;
        desc.size = sizeof(params);
        desc.usage = wgpu::BufferUsage::Uniform | wgpu::BufferUsage::CopyDst;
        std::array<wgpu::BindGroupEntry, 2> entries{};
        entries[0].binding = 0;
        entries[0].buffer = state.device.CreateBuffer(&desc);
        entries[0].size = desc.size;
        state.queue.WriteBuffer(entries[0].buffer, 0, &params, desc.size);
        entries[1].binding = 1;
        entries[1].textureView = layer->resource().texture.CreateView();
        wgpu::BindGroupDescriptor bind{};
        bind.label = label;
        bind.layout = program.GetBindGroupLayout(0);
        bind.entryCount = entries.size();
        bind.entries = entries.data();
        pass.SetPipeline(program);
        pass.SetBindGroup(0, state.device.CreateBindGroup(&bind));
        pass.Draw(3);
    }
    pass.End();
    state.submit(encoder, label);
    ++state.stats.renderPasses;
#ifndef __EMSCRIPTEN__
    // The browser presents the current canvas texture when control returns to it.
    if (impl_->surface.Present() != wgpu::Status::Success) {
        impl_->size = size2_t{0};
        return false;
    }
#endif
    ++state.stats.presentations;
    return true;
}

}  // namespace inviwo::webgpu
