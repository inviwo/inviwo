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

#include "device.h"

#include <inviwo/core/util/formats.h>
#include <inviwo/core/util/glmvec.h>

namespace inviwo::webgpu {

enum class Kind { Vertex, Index, Layer, Picking, Depth, Volume };

struct TextureFormat {
    wgpu::TextureFormat format;
    size_t bytes;
    std::string_view sampleType;
    bool storage;
};

TextureFormat textureFormat(const DataFormatBase& format, Kind kind);

// Immutable allocation identity. Changing an extent creates a new allocation.
// All operations use the originating device, even after a module reload.
struct Allocation {
    Allocation(Runtime& runtime, Kind kind, const DataFormatBase* format, size3_t extent);
    Allocation(std::shared_ptr<Device> state, Kind kind, const DataFormatBase* format,
               size3_t extent);
    Allocation(const Allocation&) = delete;
    Allocation& operator=(const Allocation&) = delete;
    ~Allocation();

    std::unique_ptr<Allocation> clone() const;
    std::unique_ptr<Allocation> resized(size3_t dimensions) const;
    void copyTo(Allocation& dst) const;
    void upload(std::span<const std::byte> bytes);
    void download(std::span<std::byte> bytes) const;
    void readTexel(size3_t pos, std::span<std::byte> bytes) const;
    void label(std::string_view name);

    std::shared_ptr<Device> state;
    Kind kind;
    const DataFormatBase* format;
    size3_t extent;
    size_t logicalBytes = 0;
    size_t physicalBytes = 0;
    TextureFormat physical{};
    wgpu::Buffer buffer;
    wgpu::Texture texture;
    std::string source;
};

// Caller holds the device lock. Handles depth conversion and layer resizing.
void blit(const Allocation& src, Allocation& dst);

}  // namespace inviwo::webgpu
