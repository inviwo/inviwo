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

#include <inviwo/webgpu/geometry/meshwebgpu.h>
#include <inviwo/webgpu/buffer/bufferwebgpu.h>

#include <algorithm>

namespace inviwo {

MeshWebGPU* MeshWebGPU::clone() const { return new MeshWebGPU{}; }
std::type_index MeshWebGPU::getTypeIndex() const { return typeid(MeshWebGPU); }

void MeshWebGPU::update(bool editable) {
    const auto refresh = [editable](const auto& source, auto& bindings) {
        bindings.clear();
        bindings.reserve(source.size());
        for (const auto& [info, buffer] : source) {
            if (editable) buffer->template getEditableRepresentation<BufferWebGPU>();
            bindings.push_back({info, buffer->template getRepresentationShared<BufferWebGPU>()});
        }
    };
    refresh(getOwner()->getBuffers(), vertices_);
    refresh(getOwner()->getIndexBuffers(), indices_);
    info_ = getOwner()->getDefaultMeshInfo();
}

bool MeshWebGPU::isValid() const {
    const auto valid = [](const auto& source, const auto& bindings) {
        return std::ranges::equal(source, bindings, [](const auto& item, const auto& binding) {
            return item.first == binding.info && binding.buffer->getOwner() == item.second.get() &&
                   binding.buffer->isValid();
        });
    };
    return getOwner() && info_ == getOwner()->getDefaultMeshInfo() &&
           valid(getOwner()->getBuffers(), vertices_) &&
           valid(getOwner()->getIndexBuffers(), indices_);
}

const BufferWebGPU* MeshWebGPU::find(BufferType type) const {
    for (const auto& vertex : vertices_) {
        if (vertex.info.type == type) return vertex.buffer.get();
    }
    return nullptr;
}

}  // namespace inviwo
