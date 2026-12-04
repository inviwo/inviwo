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

#include <inviwo/hdf5gl/volumehdftoglconverter.h>

#include <inviwo/core/datastructures/volume/volume.h>
#include <inviwo/core/util/exception.h>
#include <inviwo/core/util/logcentral.h>
#include <modules/opengl/inviwoopengl.h>
#include <modules/opengl/openglutils.h>
#include <modules/opengl/storageformat.h>
#include <modules/opengl/texture/texture3d.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <future>
#include <memory>
#include <span>

#include <fmt/chrono.h>

namespace inviwo::hdf5 {

namespace {

// Number of z slices per slab: about slabBytes, rounded up to whole chunks along z if known
size_t slabSlices(const VolumeHDF& source, size_t sliceBytes) {
    const auto dims = source.getDimensions();
    size_t slices = std::max<size_t>(1, VolumeHDF2GLConverter::slabBytes / sliceBytes);
    if (const auto chunks = source.getChunkDimensions(); chunks && chunks->z > 1) {
        slices = ((slices + chunks->z - 1) / chunks->z) * chunks->z;
    }
    return std::min(slices, dims.z);
}

/**
 * Upload the volume in z-slabs. The slabs are read into two staging buffers alternately: while
 * the GL driver copies slab i out of one buffer (glTexSubImage3D from client memory is a
 * synchronous copy, the transfer to the GPU is asynchronous) the next slab is already being read
 * and decoded into the other buffer on a background thread.
 */
void streamUpload(const VolumeHDF& source, Texture3D& texture) {
    const auto dims = source.getDimensions();
    const auto* format = texture.getDataFormat();
    const size_t sliceBytes = dims.x * dims.y * format->getSizeInBytes();
    const size_t slices = slabSlices(source, sliceBytes);

    // uninitialized staging memory, it is completely overwritten by every slab read. A
    // std::vector would zero initialize the, potentially very large, buffers, hence the arrays.
    // NOLINTBEGIN(cppcoreguidelines-avoid-c-arrays)
    std::array<std::unique_ptr<std::byte[]>, 2> staging{
        std::make_unique_for_overwrite<std::byte[]>(slices * sliceBytes),
        slices < dims.z ? std::make_unique_for_overwrite<std::byte[]>(slices * sliceBytes)
                        : nullptr};
    // NOLINTEND(cppcoreguidelines-avoid-c-arrays)

    const auto read = [&](size_t z, std::byte* dst) {
        const size_t count = std::min(slices, dims.z - z);
        source.readInto(std::span{dst, count * sliceBytes}, format, z, count);
    };

    const auto start = std::chrono::steady_clock::now();
    std::chrono::steady_clock::duration uploadTime{};

    texture.bind();
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    auto pending = std::async(std::launch::async, read, size_t{0}, staging[0].get());
    for (size_t z = 0, i = 0; z < dims.z; z += slices, ++i) {
        pending.get();  // propagates exceptions from the read
        if (z + slices < dims.z) {
            pending = std::async(std::launch::async, read, z + slices, staging[(i + 1) % 2].get());
        }

        const auto t0 = std::chrono::steady_clock::now();
        const size_t count = std::min(slices, dims.z - z);
        glTexSubImage3D(GL_TEXTURE_3D, 0, 0, 0, static_cast<GLint>(z), static_cast<GLsizei>(dims.x),
                        static_cast<GLsizei>(dims.y), static_cast<GLsizei>(count),
                        texture.getFormat(), texture.getDataType(), staging[i % 2].get());
        LGL_ERROR;
        uploadTime += std::chrono::steady_clock::now() - t0;
    }

    log::info("HDF5GL: streamed {} slab(s) of {} slices into texture in {} (upload {})",
              (dims.z + slices - 1) / slices, slices,
              std::chrono::duration_cast<std::chrono::milliseconds>(
                  std::chrono::steady_clock::now() - start),
              std::chrono::duration_cast<std::chrono::milliseconds>(uploadTime));
}

}  // namespace

std::shared_ptr<VolumeGL> VolumeHDF2GLConverter::createFrom(
    std::shared_ptr<const VolumeHDF> source) const {
    auto destination = std::make_shared<VolumeGL>(
        source->getDimensions(), source->getDataFormat(), source->getSwizzleMask(),
        source->getInterpolation(), source->getWrapping(), false,
        utilgl::getStorageFormat(source->getOwner()));

    auto& texture = *destination->getTexture();
    texture.initialize(nullptr);
    streamUpload(*source, texture);
    return destination;
}

void VolumeHDF2GLConverter::update(std::shared_ptr<const VolumeHDF> source,
                                   std::shared_ptr<VolumeGL> destination) const {
    destination->setDimensions(source->getDimensions());
    destination->setSwizzleMask(source->getSwizzleMask());
    destination->setInterpolation(source->getInterpolation());
    destination->setWrapping(source->getWrapping());

    auto& texture = *destination->getTexture();
    streamUpload(*source, texture);
    destination->setLossy(utilgl::isLossy(source->getDataFormat(), texture));
}

}  // namespace inviwo::hdf5
