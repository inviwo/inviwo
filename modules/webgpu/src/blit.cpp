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

#include <fmt/format.h>

namespace inviwo::webgpu {

void blit(const Allocation& src, Allocation& dst) {
    auto& state = *src.state;
    const bool depthIn = src.kind == Kind::Depth;
    const bool depthOut = dst.kind == Kind::Depth;
    const auto input =
        depthIn ? "texture_depth_2d" : fmt::format("texture_2d<{}>", src.physical.sampleType);
    const auto output = depthOut ? "@builtin(frag_depth) f32"
                                 : fmt::format("@location(0) vec4<{}>", dst.physical.sampleType);
    const auto result = depthIn ? (depthOut ? "v" : "vec4f(v)") : (depthOut ? "v.x" : "v");

    // Use texel centers for nearest-neighbor copies. No filtering of picking IDs.
    const auto code = fmt::format(R"(
        @group(0) @binding(0) var source: {};
        @vertex fn vertex(@builtin(vertex_index) i: u32) -> @builtin(position) vec4f {{
            let p = array(vec2f(-1,-1), vec2f(3,-1), vec2f(-1,3));
            return vec4f(p[i], 0, 1);
        }}
        @fragment fn fragment(@builtin(position) pos: vec4f) -> {} {{
            let dims = vec2f(textureDimensions(source));
            let pixel = vec2i(pos.xy * dims / vec2f({}, {}));
            let v = textureLoad(source, pixel, 0);
            return {};
        }}
    )",
                                  input, output, dst.extent.x, dst.extent.y, result);

    state.device.PushErrorScope(wgpu::ErrorFilter::Validation);
    wgpu::ShaderSourceWGSL wgsl{};
    wgsl.code = std::string_view{code};
    wgpu::ShaderModuleDescriptor shaderDesc{};
    shaderDesc.label = "Inviwo layer copy";
    shaderDesc.nextInChain = &wgsl;
    auto shader = state.device.CreateShaderModule(&shaderDesc);
    wgpu::RenderPipelineDescriptor desc{};
    desc.label = "Inviwo layer copy";
    desc.vertex.module = shader;
    desc.vertex.entryPoint = "vertex";
    wgpu::FragmentState fragment{};
    fragment.module = shader;
    fragment.entryPoint = "fragment";
    desc.fragment = &fragment;
    wgpu::ColorTargetState color{};
    wgpu::DepthStencilState depth{};
    if (depthOut) {
        depth.format = dst.physical.format;
        depth.depthCompare = wgpu::CompareFunction::Always;
        depth.depthWriteEnabled = wgpu::OptionalBool::True;
        desc.depthStencil = &depth;
    } else {
        color.format = dst.physical.format;
        fragment.targetCount = 1;
        fragment.targets = &color;
    }
    auto pipeline = state.device.CreateRenderPipeline(&desc);
    state.checkValidation("Compile WebGPU layer copy");

    state.device.PushErrorScope(wgpu::ErrorFilter::Validation);
    wgpu::BindGroupEntry entry{};
    entry.binding = 0;
    entry.textureView = src.texture.CreateView();
    wgpu::BindGroupDescriptor group{};
    group.layout = pipeline.GetBindGroupLayout(0);
    group.entryCount = 1;
    group.entries = &entry;
    auto bindGroup = state.device.CreateBindGroup(&group);
    wgpu::RenderPassDescriptor render{};
    render.label = "Inviwo layer copy";
    wgpu::RenderPassColorAttachment target{};
    wgpu::RenderPassDepthStencilAttachment depthTarget{};
    if (depthOut) {
        depthTarget.view = dst.texture.CreateView();
        depthTarget.depthLoadOp = wgpu::LoadOp::Clear;
        depthTarget.depthClearValue = 1.0f;
        depthTarget.depthStoreOp = wgpu::StoreOp::Store;
        render.depthStencilAttachment = &depthTarget;
    } else {
        target.view = dst.texture.CreateView();
        target.loadOp = wgpu::LoadOp::Clear;
        target.storeOp = wgpu::StoreOp::Store;
        render.colorAttachmentCount = 1;
        render.colorAttachments = &target;
    }
    auto encoder = state.device.CreateCommandEncoder();
    auto pass = encoder.BeginRenderPass(&render);
    pass.SetPipeline(pipeline);
    pass.SetBindGroup(0, bindGroup);
    pass.Draw(3);
    pass.End();
    state.submit(encoder, "Copy WebGPU layer");
}

}  // namespace inviwo::webgpu
