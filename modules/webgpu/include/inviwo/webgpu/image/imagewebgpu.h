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
#include <inviwo/core/datastructures/image/imagerepresentation.h>

#include <memory>
#include <vector>

namespace inviwo {

class LayerWebGPU;

/** A group of layer representations. The owning Image manages their lifetime. */
class IVW_MODULE_WEBGPU_API ImageWebGPU : public ImageRepresentation {
public:
    ImageWebGPU() = default;
    ImageWebGPU* clone() const override;
    std::type_index getTypeIndex() const override;
    size2_t getDimensions() const override;
    bool copyRepresentationsTo(ImageRepresentation* target) const override;
    size_t priority() const override { return 350; }
    dvec4 readPixel(size2_t pos, LayerType layer, size_t index = 0) const override;
    bool isValid() const override;
    void update(bool editable) override;

    const LayerWebGPU& layer(LayerType type, size_t index = 0) const;
    LayerWebGPU& editableLayer(LayerType type, size_t index = 0);
    size_t colorCount() const;

private:
    std::vector<std::weak_ptr<const LayerWebGPU>> layers_;
};

}  // namespace inviwo
