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

#include <inviwo/webgpu/rendering/renderpass.h>
#include <inviwo/webgpu/buffer/bufferwebgpu.h>
#include <inviwo/webgpu/image/layerwebgpu.h>

#include "allocation.h"

#include <inviwo/core/util/exception.h>
#include <fmt/format.h>

#include <array>
#include <vector>

namespace inviwo::webgpu {

namespace {

constexpr std::string_view fullscreen = R"(
    @vertex fn vertex(@builtin(vertex_index) i: u32) -> @builtin(position) vec4f {
        let p = array(vec2f(-1,-1), vec2f(3,-1), vec2f(-1,3));
        return vec4f(p[i], 0, 1);
    }
)";

wgpu::PrimitiveTopology topology(Topology type) {
    switch (type) {
        case Topology::Triangles:     return wgpu::PrimitiveTopology::TriangleList;
        case Topology::TriangleStrip: return wgpu::PrimitiveTopology::TriangleStrip;
        case Topology::Points:        return wgpu::PrimitiveTopology::PointList;
        case Topology::Lines:         return wgpu::PrimitiveTopology::LineList;
        case Topology::LineStrip:     return wgpu::PrimitiveTopology::LineStrip;
    }
    throw Exception("Invalid WebGPU topology");
}

wgpu::VertexFormat vertexFormat(DataFormatId format) {
    using F = wgpu::VertexFormat;
    switch (format) {
        case DataFormatId::Float32:     return F::Float32;
        case DataFormatId::Vec2Float32: return F::Float32x2;
        case DataFormatId::Vec3Float32: return F::Float32x3;
        case DataFormatId::Vec4Float32: return F::Float32x4;
        case DataFormatId::UInt32:      return F::Uint32;
        default: throw Exception("WebGPU vertex attributes require Float32 or UInt32 data");
    }
}

}  // namespace

wgpu::RenderPipeline renderPipeline(Device& state, wgpu::TextureFormat format, bool hasDepth,
                                    bool hasPicking, const Draw& draw) {
    std::string key = fmt::format("{}-{}-{}-{}-{}", static_cast<int>(format), hasDepth, hasPicking,
                                  static_cast<int>(draw.topology), draw.indices != nullptr);
    key += fmt::format("-{}-{}-{}", static_cast<int>(draw.cull), static_cast<int>(draw.depth),
                       static_cast<int>(draw.blend));
    std::vector<wgpu::VertexAttribute> attrs(draw.attributes.size());
    std::vector<wgpu::VertexBufferLayout> layouts(draw.attributes.size());
    for (size_t i = 0; i < attrs.size(); ++i) {
        const auto& input = draw.attributes[i];
        attrs[i].shaderLocation = input.location;
        attrs[i].format = vertexFormat(input.buffer->getDataFormatId());
        layouts[i].arrayStride = input.buffer->getSizeOfElement();
        layouts[i].attributeCount = 1;
        layouts[i].attributes = &attrs[i];
        key += fmt::format("-{}-{}", input.location, static_cast<int>(attrs[i].format));
    }
    key += "\n";
    key += draw.fragmentEntry;
    key += "\n";
    key += draw.shader;
    auto& cache = state.renderPipelines;
    if (const auto it = cache.find(key); it != cache.end()) return it->second;
    std::string code{draw.shader};
    if (draw.attributes.empty()) code += fullscreen;

    state.device.PushErrorScope(wgpu::ErrorFilter::Validation);
    wgpu::ShaderSourceWGSL source{};
    source.code = std::string_view{code};
    wgpu::ShaderModuleDescriptor shader{};
    shader.label = draw.label;
    shader.nextInChain = &source;
    auto module = state.device.CreateShaderModule(&shader);
    wgpu::RenderPipelineDescriptor desc{};
    desc.label = draw.label;
    desc.vertex.module = module;
    desc.vertex.entryPoint = "vertex";
    desc.vertex.bufferCount = layouts.size();
    desc.vertex.buffers = layouts.data();
    desc.primitive.topology = topology(draw.topology);
    // Offscreen vertex shaders negate clip Y to keep Inviwo's bottom row first.
    desc.primitive.frontFace = wgpu::FrontFace::CW;
    if (draw.cull == CullMode::Front) desc.primitive.cullMode = wgpu::CullMode::Front;
    if (draw.cull == CullMode::Back) desc.primitive.cullMode = wgpu::CullMode::Back;
    if (draw.indices &&
        (draw.topology == Topology::TriangleStrip || draw.topology == Topology::LineStrip)) {
        desc.primitive.stripIndexFormat = wgpu::IndexFormat::Uint32;
    }
    std::array<wgpu::ColorTargetState, 2> targets{};
    targets[0].format = format;
    wgpu::BlendState blend{};
    if (draw.blend != BlendMode::Disabled) {
        blend.color.srcFactor = wgpu::BlendFactor::SrcAlpha;
        blend.color.dstFactor = wgpu::BlendFactor::OneMinusSrcAlpha;
        blend.alpha.srcFactor = draw.blend == BlendMode::SourceAlpha ? wgpu::BlendFactor::SrcAlpha
                                                                     : wgpu::BlendFactor::One;
        blend.alpha.dstFactor = wgpu::BlendFactor::OneMinusSrcAlpha;
        targets[0].blend = &blend;
    }
    targets[1].format = wgpu::TextureFormat::RGBA8Unorm;
    wgpu::FragmentState fragment{};
    fragment.module = module;
    fragment.entryPoint = draw.fragmentEntry;
    fragment.targetCount = hasPicking ? 2 : 1;
    fragment.targets = targets.data();
    desc.fragment = &fragment;
    wgpu::DepthStencilState depth{};
    if (hasDepth) {
        depth.format = wgpu::TextureFormat::Depth32Float;
        switch (draw.depth) {
            case DepthMode::Nearest: depth.depthCompare = wgpu::CompareFunction::LessEqual; break;
            case DepthMode::Farthest:
                depth.depthCompare = wgpu::CompareFunction::GreaterEqual;
                break;
            case DepthMode::Replace:
            case DepthMode::Disabled: depth.depthCompare = wgpu::CompareFunction::Always; break;
        }
        depth.depthWriteEnabled = draw.depth != DepthMode::Disabled;
        desc.depthStencil = &depth;
    }
    auto result = state.device.CreateRenderPipeline(&desc);
    state.checkValidation(draw.label);
    if (cache.size() >= 64) cache.erase(cache.begin());
    cache.emplace(std::move(key), result);
    ++state.stats.renderPipelines;
    return result;
}

void render(RenderTarget target, const Draw& draw) {
    auto& dst = target.color.resource();
    auto& state = *dst.state;
    auto lock = state.acquire();
    const auto check = [&](const Allocation& input) {
        if (input.state != dst.state) throw Exception("Cannot mix WebGPU devices in one pass");
    };
    if (dst.kind != Kind::Layer) throw Exception("A color layer is required for rendering");
    if (draw.viewport) {
        const auto rect = *draw.viewport;
        const auto size = target.color.getDimensions();
        if (!rect.z || !rect.w || rect.x >= size.x || rect.y >= size.y ||
            rect.z > size.x - rect.x || rect.w > size.y - rect.y) {
            throw Exception("WebGPU viewport outside render target");
        }
    }
    if ((target.depth && target.depth->resource().kind != Kind::Depth) ||
        (target.picking && target.picking->resource().kind != Kind::Picking)) {
        throw Exception("Incorrect WebGPU depth or picking attachment");
    }
    for (const auto* layer : {target.depth, target.picking}) {
        if (!layer) continue;
        check(layer->resource());
        if (layer->getDimensions() != target.color.getDimensions()) {
            throw Exception("WebGPU attachment dimensions differ");
        }
    }
    for (const auto* src : draw.textures) {
        if (!src || !src->texture) throw Exception("Missing WebGPU input texture");
        check(*src);
        if (src == &dst || (target.depth && src == &target.depth->resource()) ||
            (target.picking && src == &target.picking->resource())) {
            throw Exception("WebGPU cannot sample an active attachment");
        }
    }
    if (draw.uniforms.size() % 16 != 0) throw Exception("Misaligned WebGPU uniform block");
    if (draw.attributes.size() > state.info.maxVertexBuffers) {
        throw Exception("Too many WebGPU vertex buffers");
    }
    size_t count = 3;
    for (const auto& attr : draw.attributes) {
        if (!attr.buffer || attr.buffer->getBufferTarget() != BufferTarget::Data) {
            throw Exception("Expected a WebGPU vertex buffer");
        }
        check(attr.buffer->resource());
        count = attr.buffer->getSize();
        if (count != draw.attributes.front().buffer->getSize()) {
            throw Exception("WebGPU vertex attribute counts differ");
        }
    }
    if (draw.indices) {
        check(draw.indices->resource());
        if (draw.indices->getBufferTarget() != BufferTarget::Index ||
            draw.indices->getDataFormatId() != DataFormatId::UInt32) {
            throw Exception("WebGPU index buffers must contain UInt32 indices");
        }
    }
    const auto program = draw.shader.empty()
                             ? wgpu::RenderPipeline{}
                             : renderPipeline(state, dst.physical.format, target.depth != nullptr,
                                              target.picking != nullptr, draw);
    std::vector<wgpu::BindGroupEntry> entries;
    entries.reserve(1 + draw.textures.size());
    state.device.PushErrorScope(wgpu::ErrorFilter::Validation);
    if (!draw.uniforms.empty()) {
        wgpu::BufferDescriptor desc{};
        desc.label = draw.label;
        desc.usage = wgpu::BufferUsage::Uniform | wgpu::BufferUsage::CopyDst;
        desc.size = draw.uniforms.size();
        auto& entry = entries.emplace_back();
        entry.binding = 0;
        entry.buffer = state.device.CreateBuffer(&desc);
        entry.size = desc.size;
        state.queue.WriteBuffer(entry.buffer, 0, draw.uniforms.data(), draw.uniforms.size());
    }
    for (size_t i = 0; i < draw.textures.size(); ++i) {
        auto& entry = entries.emplace_back();
        entry.binding = static_cast<uint32_t>(i + 1);
        entry.textureView = draw.textures[i]->texture.CreateView();
    }
    std::array<wgpu::RenderPassColorAttachment, 2> colors{};
    const auto load = draw.clear ? wgpu::LoadOp::Clear : wgpu::LoadOp::Load;
    colors[0].view = dst.texture.CreateView();
    colors[0].loadOp = load;
    colors[0].storeOp = wgpu::StoreOp::Store;
    const auto& c = draw.clearColor;
    colors[0].clearValue = {c.r, c.g, c.b, c.a};
    if (target.picking) {
        colors[1].view = target.picking->resource().texture.CreateView();
        colors[1].loadOp = load;
        colors[1].storeOp = wgpu::StoreOp::Store;
        colors[1].clearValue = {0, 0, 0, 0};
    }
    wgpu::RenderPassDescriptor desc{};
    desc.label = draw.label;
    desc.colorAttachmentCount = target.picking ? 2 : 1;
    desc.colorAttachments = colors.data();
    wgpu::RenderPassDepthStencilAttachment depth{};
    if (target.depth) {
        depth.view = target.depth->resource().texture.CreateView();
        depth.depthLoadOp = load;
        depth.depthStoreOp = wgpu::StoreOp::Store;
        depth.depthClearValue = draw.depth == DepthMode::Farthest ? 0.0f : 1.0f;
        desc.depthStencilAttachment = &depth;
    }
    auto encoder = state.device.CreateCommandEncoder();
    auto pass = encoder.BeginRenderPass(&desc);
    if (program) {
        pass.SetPipeline(program);
        if (draw.viewport) {
            const auto v = *draw.viewport;
            pass.SetViewport(static_cast<float>(v.x), static_cast<float>(v.y),
                             static_cast<float>(v.z), static_cast<float>(v.w), 0.0f, 1.0f);
            pass.SetScissorRect(v.x, v.y, v.z, v.w);
        }
        if (!entries.empty()) {
            wgpu::BindGroupDescriptor bind{};
            bind.label = draw.label;
            bind.layout = program.GetBindGroupLayout(0);
            bind.entryCount = entries.size();
            bind.entries = entries.data();
            pass.SetBindGroup(0, state.device.CreateBindGroup(&bind));
        }
        for (size_t i = 0; i < draw.attributes.size(); ++i) {
            pass.SetVertexBuffer(static_cast<uint32_t>(i),
                                 draw.attributes[i].buffer->resource().buffer);
        }
        if (draw.indices) {
            pass.SetIndexBuffer(draw.indices->resource().buffer, wgpu::IndexFormat::Uint32);
            pass.DrawIndexed(static_cast<uint32_t>(draw.indices->getSize()), draw.instances);
        } else {
            pass.Draw(static_cast<uint32_t>(count), draw.instances);
        }
    }
    pass.End();
    state.submit(encoder, draw.label);
    ++state.stats.renderPasses;
}

}  // namespace inviwo::webgpu
