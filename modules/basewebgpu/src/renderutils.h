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

#include <inviwo/webgpu/image/imagewebgpu.h>
#include <inviwo/webgpu/rendering/renderpass.h>
#include <inviwo/core/datastructures/image/image.h>
#include <inviwo/core/datastructures/transferfunction.h>
#include <inviwo/core/processors/processorstatus.h>

#include <functional>
#include <memory>
#include <span>

namespace inviwo {
class InviwoApplication;
}  // namespace inviwo

namespace inviwo::webgpu {

template <typename T>
std::span<const std::byte> uniforms(const T& value) {
    static_assert(sizeof(T) % 16 == 0);
    return std::as_bytes(std::span{&value, 1});
}

RenderTarget attachments(ImageWebGPU& image);
std::function<ProcessorStatus()> renderReady(InviwoApplication* app,
                                             std::function<ProcessorStatus()> inputs);
void clearImage(ImageWebGPU& image, vec4 color);
std::shared_ptr<Image> filteredImage(const Image& input, const DataFormatBase* format);
void checkSampleFormat(const DataFormatBase& format);
uvec4 sampleChannels(const Layer& layer);
std::shared_ptr<Layer> makeLookup(const TransferFunction& transfer);

}  // namespace inviwo::webgpu
