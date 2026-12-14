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
#include <inviwo/core/datastructures/geometry/mesh.h>
#include <inviwo/core/datastructures/geometry/meshrepresentation.h>

#include <memory>
#include <span>
#include <vector>

namespace inviwo {

class BufferWebGPU;

/** Buffer bindings for one revision of a Mesh. The mesh owns its buffers. */
class IVW_MODULE_WEBGPU_API MeshWebGPU : public MeshRepresentation {
public:
    struct Vertex {
        Mesh::BufferInfo info;
        std::shared_ptr<const BufferWebGPU> buffer;
    };
    struct Index {
        Mesh::MeshInfo info;
        std::shared_ptr<const BufferWebGPU> buffer;
    };

    MeshWebGPU* clone() const override;
    std::type_index getTypeIndex() const override;
    void update(bool editable) override;
    bool isValid() const override;
    Mesh::MeshInfo defaultInfo() const { return info_; }
    std::span<const Vertex> vertices() const { return vertices_; }
    std::span<const Index> indices() const { return indices_; }
    const BufferWebGPU* find(BufferType type) const;

private:
    Mesh::MeshInfo info_;
    std::vector<Vertex> vertices_;
    std::vector<Index> indices_;
};

}  // namespace inviwo
