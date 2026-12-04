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

#include <inviwo/hdf5gl/hdf5glmoduledefine.h>

#include <inviwo/core/datastructures/representationconverter.h>
#include <inviwo/core/datastructures/volume/volumerepresentation.h>
#include <modules/hdf5/datastructures/volumehdf.h>
#include <modules/opengl/volume/volumegl.h>

#include <memory>

namespace inviwo::hdf5 {

/**
 * Uploads the data of a VolumeHDF directly into the texture of a VolumeGL without creating an
 * intermediate VolumeRAM. The volume is streamed in z-slabs of about slabBytes: while the GL
 * driver copies one slab out of a staging buffer with glTexSubImage3D, the next slab is already
 * being read from the HDF5 file (concurrently, see ChunkedRead) into a second staging buffer on a
 * background thread. Hence the memory overhead stays at two slabs regardless of the volume size,
 * and the upload overlaps with the decoding. The requested utilgl::StorageFormat of the owning
 * Volume is honored.
 */
class IVW_MODULE_HDF5GL_API VolumeHDF2GLConverter
    : public RepresentationConverterType<VolumeRepresentation, VolumeHDF, VolumeGL> {
public:
    virtual std::shared_ptr<VolumeGL> createFrom(
        std::shared_ptr<const VolumeHDF> source) const override;
    virtual void update(std::shared_ptr<const VolumeHDF> source,
                        std::shared_ptr<VolumeGL> destination) const override;

    /// Target size of one slab in bytes
    static constexpr size_t slabBytes = 128u << 20;
};

}  // namespace inviwo::hdf5
