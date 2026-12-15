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

#include <inviwo/webgpu/image/imagewebgpu.h>
#include <inviwo/webgpu/image/layerwebgpu.h>

#include "allocation.h"

#include <inviwo/core/datastructures/image/image.h>
#include <inviwo/core/datastructures/image/layer.h>
#include <inviwo/core/datastructures/image/layerram.h>
#include <inviwo/core/util/exception.h>

#include <algorithm>
#include <cstddef>

namespace inviwo {

ImageWebGPU* ImageWebGPU::clone() const {
    // Image clones its child layers after the DataGroup copy constructor.
    return new ImageWebGPU{};
}

std::type_index ImageWebGPU::getTypeIndex() const { return typeid(ImageWebGPU); }
size2_t ImageWebGPU::getDimensions() const { return getOwner()->getDimensions(); }
size_t ImageWebGPU::colorCount() const { return getOwner()->getNumberOfColorLayers(); }

const LayerWebGPU& ImageWebGPU::layer(LayerType type, size_t index) const {
    const auto* child = getOwner()->getLayer(type, index);
    if (!child) throw Exception("Missing WebGPU image layer");
    return *child->getRepresentation<LayerWebGPU>();
}

LayerWebGPU& ImageWebGPU::editableLayer(LayerType type, size_t index) {
    auto* child = getOwner()->getLayer(type, index);
    if (!child) throw Exception("Missing WebGPU image layer");
    return *child->getEditableRepresentation<LayerWebGPU>();
}

void ImageWebGPU::update(bool editable) {
    layers_.clear();
    const auto add = [&](Layer* child) {
        if (!child) return;
        if (editable) child->getEditableRepresentation<LayerWebGPU>();
        layers_.push_back(child->getRepresentationShared<LayerWebGPU>());
    };
    for (size_t i = 0; i < colorCount(); ++i) add(getOwner()->getColorLayer(i));
    add(getOwner()->getDepthLayer());
    add(getOwner()->getPickingLayer());
}

bool ImageWebGPU::isValid() const {
    if (!getOwner()) return false;
    const auto expected = colorCount() + (getOwner()->getDepthLayer() ? 1 : 0) +
                          (getOwner()->getPickingLayer() ? 1 : 0);
    return layers_.size() == expected && std::ranges::all_of(layers_, [](const auto& layer) {
               const auto rep = layer.lock();
               return rep && rep->isValid();
           });
}

bool ImageWebGPU::copyRepresentationsTo(ImageRepresentation* target) const {
    auto* dst = dynamic_cast<ImageWebGPU*>(target);
    if (!dst || dst->colorCount() != colorCount()) return false;
    const auto copy = [&](LayerType type, size_t index = 0) {
        if (!getOwner()->getLayer(type, index)) return !dst->getOwner()->getLayer(type, index);
        if (!dst->getOwner()->getLayer(type, index)) return false;
        return layer(type, index).copyRepresentationsTo(&dst->editableLayer(type, index));
    };
    for (size_t i = 0; i < colorCount(); ++i) {
        if (!copy(LayerType::Color, i)) return false;
    }
    return copy(LayerType::Depth) && copy(LayerType::Picking);
}

dvec4 ImageWebGPU::readPixel(size2_t pos, LayerType type, size_t index) const {
    const auto dims = getDimensions();
    if (pos.x >= dims.x || pos.y >= dims.y || (type == LayerType::Color && index >= colorCount())) {
        throw Exception("WebGPU pixel outside image");
    }
    const auto& src = layer(type, index).resource();
    auto result = createLayerRAM(size2_t{1, 1}, type, src.format);
    src.readTexel(size3_t{pos, 0},
                  {static_cast<std::byte*>(result->getData()), src.format->getSizeInBytes()});
    return result->getAsDVec4({0, 0});
}

}  // namespace inviwo
