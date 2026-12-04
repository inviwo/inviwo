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

#include <modules/hdf5/hdf5moduledefine.h>

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <span>
#include <vector>

#include <warn/push>
#include <warn/ignore/all>
#include <H5Cpp.h>
#include <warn/pop>

namespace inviwo {

class DataFormatBase;

namespace hdf5 {

/**
 * Enable or disable direct chunk reading globally, see ChunkedRead. Enabled by default.
 */
IVW_MODULE_HDF5_API void setDirectChunkRead(bool enable);
IVW_MODULE_HDF5_API bool directChunkRead();

/**
 * Number of threads used to decode chunks in ChunkedRead::execute. Defaults to the hardware
 * concurrency. Values below 1 are treated as 1.
 */
IVW_MODULE_HDF5_API void setDecodeThreads(unsigned threads);
IVW_MODULE_HDF5_API unsigned decodeThreads();

/**
 * Drop all cached chunk indices. Indices are keyed on file path, size and modification time, so
 * this is only needed to release memory.
 */
IVW_MODULE_HDF5_API void clearChunkIndexCache();

struct ChunkIndex;

/**
 * @brief Reads a hyperslab of a chunked, optionally shuffle + deflate compressed, dataset
 * without going through the HDF5 library.
 *
 * The HDF5 library serializes all access through a global lock and, even with its internal
 * thread pool, reads and scatters every chunk one at a time. ChunkedRead instead asks the library
 * only for the file location of the chunks of the selection (see H5Dget_chunk_info_by_coord,
 * cached per dataset) and then reads the raw chunks itself: adjacent chunks are coalesced into
 * large sequential reads, and the decompression, unshuffling and scattering into the destination
 * are done concurrently by decodeThreads() worker threads. This is the same approach taken by
 * e.g. kerchunk/zarr. When the selection occupies one contiguous range of a file that has not
 * been read before, that range is first read sequentially once so that the index lookups and
 * chunk reads are served from the file cache instead of seeking through the file, which matters
 * on hard disks.
 *
 * Only datasets whose stored bytes need no conversion are supported: the file datatype must equal
 * the requested memory type (no endianness, size or class conversion), the filter pipeline may
 * contain only the shuffle and deflate filters, the file must use the default (sec2) file driver,
 * and the selection may not use strides. Chunks that are not allocated in the file are filled
 * with the fill value of the dataset. Anything else makes plan() return std::nullopt and the
 * caller should fall back to H5Dread.
 */
class IVW_MODULE_HDF5_API ChunkedRead {
public:
    /**
     * Plan a direct read of the hyperslab given by the row major @p start, @p count and @p stride
     * of @p dataset in @p file, converting nothing, i.e. @p format must match the file datatype.
     * The locations of the chunks are looked up and cached per dataset on the first call.
     * Must be called while holding Handle::globalMutex().
     * @return std::nullopt if the dataset or selection is not eligible for direct reading.
     */
    static std::optional<ChunkedRead> plan(const H5::DataSet& dataset,
                                           const std::filesystem::path& file,
                                           std::span<const hsize_t> start,
                                           std::span<const hsize_t> count,
                                           std::span<const hsize_t> stride,
                                           const DataFormatBase* format);

    /**
     * Read the planned hyperslab into @p dst in row major order of @p count. Makes no HDF5 calls,
     * so Handle::globalMutex() must not be held while calling this.
     * @throws Exception if @p dst has the wrong size, the file can not be read, or a chunk is
     *         corrupt.
     */
    void execute(std::span<std::byte> dst) const;

    /// Number of chunks intersecting the selection that are allocated in the file
    size_t numChunks() const { return chunks_.size(); }
    /// True if every chunk intersecting the selection is allocated in the file
    bool complete() const { return complete_; }
    /// Size of the selection in bytes
    size_t sizeInBytes() const;

private:
    ChunkedRead() = default;

    std::shared_ptr<const ChunkIndex> index_;
    std::filesystem::path file_;
    std::vector<hsize_t> start_;
    std::vector<hsize_t> count_;
    std::vector<std::uint32_t> chunks_;  // allocated chunks of the selection, by grid cell,
                                         // sorted by file address
    bool complete_ = true;
};

}  // namespace hdf5

}  // namespace inviwo
