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

#include <inviwo/webgpu/rendering/meshdrawerwebgpu.h>
#include <inviwo/webgpu/geometry/meshwebgpu.h>
#include <inviwo/webgpu/buffer/bufferwebgpu.h>
#include <inviwo/core/util/exception.h>

#include <vector>

namespace inviwo {

namespace {
webgpu::Topology topology(Mesh::MeshInfo info) {
    using enum webgpu::Topology;
    if (info.ct == ConnectivityType::None) {
        switch (info.dt) {
            case DrawType::Points:    return Points;
            case DrawType::Lines:     return Lines;
            case DrawType::Triangles: return Triangles;
            default:                  break;
        }
    } else if (info.ct == ConnectivityType::Strip) {
        if (info.dt == DrawType::Lines) return LineStrip;
        if (info.dt == DrawType::Triangles) return TriangleStrip;
    }
    throw Exception(SourceContext{}, "Unsupported WebGPU mesh topology {} / {}", info.dt, info.ct);
}
}  // namespace

void MeshDrawerWebGPU::draw(const MeshWebGPU& mesh, std::span<const Input> inputs,
                            webgpu::RenderTarget target, webgpu::Draw draw) {
    if (!mesh.isValid()) throw Exception("WebGPU mesh bindings have changed");
    if (inputs.empty() || draw.shader.empty()) throw Exception("Expected mesh inputs and shader");
    std::vector<webgpu::Attribute> attributes;
    attributes.reserve(inputs.size());
    for (const auto& input : inputs) {
        const auto* buffer = mesh.find(input.type);
        if (!buffer)
            throw Exception(SourceContext{}, "Missing WebGPU vertex attribute {}", input.type);
        attributes.push_back({buffer, input.location});
    }
    draw.attributes = attributes;
    if (attributes.front().buffer->getSize() != 0) {
        const auto issue = [&](Mesh::MeshInfo info, const BufferWebGPU* indices) {
            if (indices && indices->getSize() == 0) return;
            draw.indices = indices;
            draw.topology = topology(info);
            webgpu::render(target, draw);
            draw.clear = false;
        };
        if (mesh.indices().empty()) issue(mesh.defaultInfo(), nullptr);
        for (const auto& [info, indices] : mesh.indices()) issue(info, indices.get());
    }
    if (draw.clear)
        webgpu::render(target, {.label = draw.label,
                                .shader = {},
                                .farthest = draw.farthest,
                                .clearColor = draw.clearColor});
}

}  // namespace inviwo
