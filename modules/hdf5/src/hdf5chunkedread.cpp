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

#include <modules/hdf5/hdf5chunkedread.h>

#include <modules/hdf5/hdf5types.h>

#include <inviwo/core/util/exception.h>
#include <inviwo/core/util/formats.h>
#include <inviwo/core/util/logcentral.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cerrno>
#include <chrono>
#include <condition_variable>
#include <cstring>
#include <deque>
#include <exception>
#include <functional>
#include <limits>
#include <mutex>
#include <numeric>
#include <string>
#include <thread>
#include <utility>

#include <fmt/format.h>
#include <fmt/std.h>
#include <fmt/chrono.h>

#include <warn/push>
#include <warn/ignore/all>
#include <hdf5.h>
#include <zlib.h>
#include <warn/pop>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#else
#include <fcntl.h>
#include <unistd.h>
#endif

// Direct chunk reading relies on H5Dchunk_iter reporting physical file addresses (including any
// user block), which is the case from 1.14.4 on. We require HDF5 2.0 or later.
static_assert(H5_VERSION_GE(2, 0, 0), "HDF5 2.0 or later is required");

namespace inviwo::hdf5 {

namespace {

// NOLINTBEGIN(cppcoreguidelines-avoid-non-const-global-variables)
// Process wide settings that can be changed at runtime through setDirectChunkRead and
// setDecodeThreads, hence they cannot be const. They are atomic so access is thread safe.
std::atomic<bool> directChunkReadEnabled{true};
std::atomic<unsigned> decodeThreadCount{std::max(1u, std::thread::hardware_concurrency())};
// NOLINTEND(cppcoreguidelines-avoid-non-const-global-variables)

constexpr size_t maxRank = H5S_MAX_RANK;
constexpr size_t runBytes = 4 << 20;      // target size of one sequential read
constexpr size_t maxGapBytes = 64 << 10;  // read over gaps smaller than this instead of seeking
constexpr size_t chunksPerWorkItem = 32;  // decode granularity
constexpr size_t prefetchBlockBytes = 64 << 20;  // sequential read-ahead while indexing

}  // namespace

/**
 * Per dataset description of the chunk layout plus the file location of every chunk of the
 * regular chunk grid. Locations are looked up lazily, only for the chunks of the selections that
 * are actually read, since enumerating the complete index of a large dataset (e.g. with
 * H5Dchunk_iter) touches thousands of B-tree nodes scattered over the file, which takes minutes
 * on a cold hard disk. The index is shared between reads and must only be modified while holding
 * Handle::globalMutex().
 */
struct ChunkIndex {
    struct Chunk {
        haddr_t addr = HADDR_UNDEF;
        hsize_t size = unknownSize;
        unsigned filterMask = 0;

        bool known() const { return size != unknownSize; }
        bool allocated() const { return known() && addr != HADDR_UNDEF && size > 0; }
    };
    static constexpr hsize_t unknownSize = std::numeric_limits<hsize_t>::max();

    size_t rank = 0;
    size_t elementSize = 0;
    size_t chunkBytes = 0;
    const DataFormatBase* format = nullptr;  // the format the stored bytes are in
    std::vector<hsize_t> dims;               // dataset extent, row major
    std::vector<hsize_t> chunkDims;          // chunk extent, row major
    std::vector<hsize_t> gridDims;           // number of chunks per dim
    std::vector<H5Z_filter_t> filters;       // pipeline order
    std::vector<std::byte> fill;             // elementSize bytes
    std::vector<Chunk> chunks;               // one per grid cell, row major over gridDims
    size_t watermark = 0;                    // all cells with linear index < watermark are known

    size_t linear(std::span<const hsize_t> grid) const {
        size_t index = 0;
        for (size_t d = 0; d < rank; ++d) index = index * gridDims[d] + grid[d];
        return index;
    }
    void gridOf(size_t linear, std::span<hsize_t> grid) const {
        for (size_t d = rank; d-- > 0;) {
            grid[d] = linear % gridDims[d];
            linear /= gridDims[d];
        }
    }
};

namespace {

// ----------------------------------------------------------------------------------------------
// Chunk index construction and cache
// ----------------------------------------------------------------------------------------------

struct IndexKey {
    std::filesystem::path file;
    std::string dataset;
    std::uintmax_t fileSize;
    std::filesystem::file_time_type modified;

    bool operator==(const IndexKey&) const = default;
};

struct IndexCache {
    std::mutex mutex;
    std::deque<std::pair<IndexKey, std::shared_ptr<ChunkIndex>>> entries;
    static constexpr size_t capacity = 8;

    std::shared_ptr<ChunkIndex> find(const IndexKey& key) {
        const std::scoped_lock lock{mutex};
        const auto it = std::ranges::find(entries, key, &decltype(entries)::value_type::first);
        if (it == entries.end()) return nullptr;
        auto index = it->second;
        entries.erase(it);
        entries.emplace_back(key, index);  // most recently used last
        return index;
    }
    void insert(IndexKey key, std::shared_ptr<ChunkIndex> index) {
        const std::scoped_lock lock{mutex};
        entries.emplace_back(std::move(key), std::move(index));
        while (entries.size() > capacity) entries.pop_front();
    }
    void clear() {
        const std::scoped_lock lock{mutex};
        entries.clear();
    }
};

IndexCache& indexCache() {
    static IndexCache cache;
    return cache;
}

/// RAII wrapper closing an hid_t with the given function
template <herr_t (*Close)(hid_t)>
struct Id {
    hid_t id;
    explicit Id(hid_t anId) : id{anId} {}
    Id(const Id&) = delete;
    Id& operator=(const Id&) = delete;
    Id(Id&&) = delete;
    Id& operator=(Id&&) = delete;
    ~Id() {
        if (id >= 0) Close(id);
    }
    explicit operator bool() const { return id >= 0; }
};
using PropertyList = Id<H5Pclose>;
using Type = Id<H5Tclose>;
using Space = Id<H5Sclose>;
using File = Id<H5Fclose>;

bool isSupportedFileDriver(hid_t dataset) {
    const File file{H5Iget_file_id(dataset)};
    if (!file) return false;
    const PropertyList fapl{H5Fget_access_plist(file.id)};
    if (!fapl) return false;
    const hid_t driver = H5Pget_driver(fapl.id);
    // On Windows H5FD_WINDOWS is an alias for H5FD_SEC2
    return driver == H5FD_SEC2;
}

/// Verify that the bytes stored in the file are exactly the requested format
bool storedAsFormat(hid_t dataset, const DataFormatBase* format) {
    const Type fileType{H5Dget_type(dataset)};
    if (!fileType) return false;
    const auto predType = util::getPredType(format);
    return H5Tequal(fileType.id, predType.getId()) > 0 &&
           H5Tget_size(fileType.id) == format->getSizeInBytes();
}

// Only shuffle followed by deflate (in any subset) is supported
std::optional<std::vector<H5Z_filter_t>> supportedFilters(hid_t dcpl) {
    const int nfilters = H5Pget_nfilters(dcpl);
    if (nfilters < 0) return std::nullopt;
    std::vector<H5Z_filter_t> filters;
    for (unsigned i = 0; std::cmp_less(i, nfilters); ++i) {
        unsigned flags = 0;
        size_t cdNelmts = 0;
        const H5Z_filter_t filter =
            H5Pget_filter2(dcpl, i, &flags, &cdNelmts, nullptr, 0, nullptr, nullptr);
        if (filter != H5Z_FILTER_SHUFFLE && filter != H5Z_FILTER_DEFLATE) return std::nullopt;
        if (!filters.empty() && filter == H5Z_FILTER_SHUFFLE) return std::nullopt;
        if (std::ranges::contains(filters, filter)) return std::nullopt;
        filters.push_back(filter);
    }
    return filters;
}

constexpr size_t maxGridCells = 64u << 20;  // bail out on absurdly large chunk grids

std::shared_ptr<ChunkIndex> buildIndex(hid_t dataset, const DataFormatBase* format) {
    const PropertyList dcpl{H5Dget_create_plist(dataset)};
    if (!dcpl || H5Pget_layout(dcpl.id) != H5D_CHUNKED) return nullptr;
    if (!storedAsFormat(dataset, format)) return nullptr;
    if (!isSupportedFileDriver(dataset)) return nullptr;

    auto filters = supportedFilters(dcpl.id);
    if (!filters) return nullptr;

    auto index = std::make_shared<ChunkIndex>();
    index->filters = std::move(*filters);
    index->format = format;
    index->elementSize = format->getSizeInBytes();

    const Space space{H5Dget_space(dataset)};
    const int rank = H5Sget_simple_extent_ndims(space.id);
    if (rank <= 0 || std::cmp_greater(rank, maxRank)) return nullptr;
    index->rank = static_cast<size_t>(rank);
    index->dims.resize(index->rank);
    index->chunkDims.resize(index->rank);
    index->gridDims.resize(index->rank);
    H5Sget_simple_extent_dims(space.id, index->dims.data(), nullptr);
    if (H5Pget_chunk(dcpl.id, rank, index->chunkDims.data()) < 0) return nullptr;
    index->chunkBytes = std::accumulate(index->chunkDims.begin(), index->chunkDims.end(),
                                        index->elementSize, std::multiplies<>{});

    size_t cells = 1;
    for (size_t d = 0; d < index->rank; ++d) {
        if (index->chunkDims[d] == 0) return nullptr;
        index->gridDims[d] = (index->dims[d] + index->chunkDims[d] - 1) / index->chunkDims[d];
        cells *= index->gridDims[d];
        if (cells > maxGridCells) return nullptr;
    }
    index->chunks.resize(cells);

    index->fill.assign(index->elementSize, std::byte{0});
    H5D_fill_value_t fillStatus = H5D_FILL_VALUE_UNDEFINED;
    if (H5Pfill_value_defined(dcpl.id, &fillStatus) >= 0 &&
        fillStatus == H5D_FILL_VALUE_USER_DEFINED) {
        const auto predType = util::getPredType(format);
        if (H5Pget_fill_value(dcpl.id, predType.getId(), index->fill.data()) < 0) return nullptr;
    }
    return index;
}

std::shared_ptr<ChunkIndex> getIndex(const H5::DataSet& dataset, const std::filesystem::path& file,
                                     const DataFormatBase* format) {
    std::error_code ec;
    const IndexKey key{.file = file,
                       .dataset = dataset.getObjName(),
                       .fileSize = std::filesystem::file_size(file, ec),
                       .modified = std::filesystem::last_write_time(file, ec)};
    if (ec) return nullptr;

    if (auto index = indexCache().find(key)) {
        // The index is only valid for the format the data is stored in
        return index->format == format ? index : nullptr;
    }
    auto index = buildIndex(dataset.getId(), format);
    if (index) indexCache().insert(key, index);
    return index;
}

// ----------------------------------------------------------------------------------------------
// Raw file access
// ----------------------------------------------------------------------------------------------

class RandomAccessFile {
public:
    explicit RandomAccessFile(const std::filesystem::path& path)
#ifdef _WIN32
        // No FILE_FLAG_SEQUENTIAL_SCAN: the cache manager would then drop the pages behind the
        // read position early, but the prefetched data must stay cached until it is read again.
        : handle_{CreateFileW(path.c_str(), GENERIC_READ,
                              FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                              OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr)} {
        if (handle_ == INVALID_HANDLE_VALUE) {
            throw Exception{SourceContext{}, "Could not open {} for reading (error {})", path,
                            GetLastError()};
        }
#else
        // open is a POSIX variadic function, there is no non-variadic alternative that gives a
        // file descriptor for pread.
        // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg)
        : fd_{::open(path.c_str(), O_RDONLY)} {
        if (fd_ < 0) {
            throw Exception{SourceContext{}, "Could not open {} for reading (errno {})", path,
                            errno};
        }
#endif
    }
    RandomAccessFile(const RandomAccessFile&) = delete;
    RandomAccessFile& operator=(const RandomAccessFile&) = delete;
    RandomAccessFile(RandomAccessFile&&) = delete;
    RandomAccessFile& operator=(RandomAccessFile&&) = delete;
    ~RandomAccessFile() {
#ifdef _WIN32
        CloseHandle(handle_);
#else
        ::close(fd_);
#endif
    }

    void read(std::uint64_t offset, std::span<std::byte> dst) const {
        while (!dst.empty()) {
#ifdef _WIN32
            OVERLAPPED overlapped{};
            overlapped.Offset = static_cast<DWORD>(offset & 0xFFFFFFFFu);
            overlapped.OffsetHigh = static_cast<DWORD>(offset >> 32);
            DWORD bytesRead = 0;
            const auto toRead = static_cast<DWORD>(std::min<size_t>(dst.size(), 1u << 30));
            if (!ReadFile(handle_, dst.data(), toRead, &bytesRead, &overlapped) || bytesRead == 0) {
                throw Exception{SourceContext{}, "Read of {} bytes at offset {} failed (error {})",
                                dst.size(), offset, GetLastError()};
            }
#else
            const auto bytesRead = ::pread(fd_, dst.data(), dst.size(), static_cast<off_t>(offset));
            if (bytesRead <= 0) {
                throw Exception{SourceContext{}, "Read of {} bytes at offset {} failed (errno {})",
                                dst.size(), offset, errno};
            }
#endif
            offset += static_cast<std::uint64_t>(bytesRead);
            dst = dst.subspan(static_cast<size_t>(bytesRead));
        }
    }

private:
#ifdef _WIN32
    HANDLE handle_ = INVALID_HANDLE_VALUE;
#else
    int fd_ = -1;
#endif
};

/**
 * Fill in the index for all grid cells up to and including @p lastLinear (row major linear cell
 * index) by iterating the chunk index of the dataset with H5Dchunk_iter, which visits the
 * allocated chunks in row major order so the iteration can stop early. Cells that are not
 * visited are unallocated.
 *
 * Reading the index of a large dataset touches thousands of index nodes scattered over the file,
 * which takes minutes on a cold hard disk. Since files are typically written in the same order
 * as they are indexed, the callback reads the file sequentially in large blocks just ahead of
 * the chunk addresses it sees, so that subsequent node reads, and the chunk reads that follow,
 * are served from the file cache. Large gaps (other datasets) are skipped.
 */
// The prefetching logic in the H5Dchunk_iter callback is tightly coupled to the iteration state,
// splitting it into smaller functions would only obscure it.
// NOLINTNEXTLINE(readability-function-cognitive-complexity)
void scanIndex(hid_t dataset, ChunkIndex& index, const std::filesystem::path& file,
               size_t lastLinear) {
    struct State {
        ChunkIndex& index;
        size_t stopAfter;
        size_t visited = 0;
        std::optional<RandomAccessFile> file;
        std::uint64_t fileSize = 0;
        std::uint64_t frontier = 0;
        std::uint64_t prefetched = 0;
        std::vector<std::byte> buffer;
        std::exception_ptr error;
    } state{.index = index, .stopAfter = lastLinear, .file = {}, .buffer = {}, .error = {}};

    std::error_code ec;
    state.fileSize = std::filesystem::file_size(file, ec);
    if (!ec) {
        try {
            state.file.emplace(file);
            state.buffer.resize(prefetchBlockBytes);
        } catch (const Exception&) {
            state.file.reset();  // no prefetching, the index is still read correctly
        }
    }

    // The parameter list is dictated by the H5D_chunk_iter_op_t callback signature.
    // NOLINTNEXTLINE(bugprone-easily-swappable-parameters)
    const auto callback = [](const hsize_t* offset, unsigned filterMask, haddr_t addr, hsize_t size,
                             void* opData) -> int {
        auto& s = *static_cast<State*>(opData);
        auto& idx = s.index;
        std::array<hsize_t, maxRank> grid{};
        for (size_t d = 0; d < idx.rank; ++d) grid[d] = offset[d] / idx.chunkDims[d];
        const size_t linear = idx.linear(std::span<const hsize_t>{grid.data(), idx.rank});
        if (linear < idx.watermark) return 0;  // already known from an earlier scan

        if (s.file && addr != HADDR_UNDEF && addr + size > s.frontier) {
            // Read ahead from the chunk (skipping any gap) or continue from the frontier
            const std::uint64_t begin = addr > s.frontier ? addr : s.frontier;
            const std::uint64_t end = std::min(begin + s.buffer.size(), s.fileSize);
            if (end > begin) {
                try {
                    s.file->read(begin, std::span{s.buffer}.first(end - begin));
                    s.prefetched += end - begin;
                } catch (...) {
                    s.file.reset();  // stop prefetching but keep indexing
                }
            }
            s.frontier = end;
        }

        idx.chunks[linear] = {.addr = addr, .size = size, .filterMask = filterMask};
        ++s.visited;
        return linear >= s.stopAfter ? 1 : 0;
    };

    const auto start = std::chrono::steady_clock::now();
    if (H5Dchunk_iter(dataset, H5P_DEFAULT, callback, &state) < 0) {
        throw Exception{SourceContext{}, "Could not iterate the chunk index of {}", file};
    }

    // Everything up to the last visited cell is now known, unvisited cells are unallocated
    const size_t end = std::min(lastLinear + 1, index.chunks.size());
    for (size_t i = index.watermark; i < end; ++i) {
        if (!index.chunks[i].known()) index.chunks[i] = {.addr = HADDR_UNDEF, .size = 0};
    }
    index.watermark = end;

    log::info("HDF5: indexed {} chunks of {}, prefetched {:.1f} MB, in {}", state.visited, file,
              static_cast<double>(state.prefetched) / 1e6,
              std::chrono::duration_cast<std::chrono::milliseconds>(
                  std::chrono::steady_clock::now() - start));
}

// ----------------------------------------------------------------------------------------------
// Chunk decoding
// ----------------------------------------------------------------------------------------------

class Inflater {
public:
    Inflater() {
        if (inflateInit(&stream_) != Z_OK) {
            throw Exception{SourceContext{}, "Could not initialize zlib"};
        }
    }
    Inflater(const Inflater&) = delete;
    Inflater& operator=(const Inflater&) = delete;
    Inflater(Inflater&&) = delete;
    Inflater& operator=(Inflater&&) = delete;
    ~Inflater() { inflateEnd(&stream_); }

    /// Inflate @p src into @p dst, returns the number of bytes produced
    size_t operator()(std::span<const std::byte> src, std::span<std::byte> dst) {
        inflateReset(&stream_);
        // NOLINTBEGIN(cppcoreguidelines-pro-type-const-cast,cppcoreguidelines-pro-type-reinterpret-cast)
        // zlib's z_stream takes non-const Bytef* pointers, also for the input, which it does not
        // modify. std::byte and Bytef (unsigned char) may alias each other.
        stream_.next_in = const_cast<Bytef*>(reinterpret_cast<const Bytef*>(src.data()));
        stream_.avail_in = static_cast<uInt>(src.size());
        stream_.next_out = reinterpret_cast<Bytef*>(dst.data());
        // NOLINTEND(cppcoreguidelines-pro-type-const-cast,cppcoreguidelines-pro-type-reinterpret-cast)
        stream_.avail_out = static_cast<uInt>(dst.size());
        const int status = inflate(&stream_, Z_FINISH);
        if (status != Z_STREAM_END) {
            throw Exception{SourceContext{}, "Inflating chunk failed: {}",
                            stream_.msg ? stream_.msg : fmt::to_string(status)};
        }
        return dst.size() - stream_.avail_out;
    }

private:
    z_stream stream_{};
};

void unshuffle(std::span<const std::byte> src, std::span<std::byte> dst, size_t elementSize) {
    const size_t count = src.size() / elementSize;
    const size_t shuffled = count * elementSize;
    if (elementSize == 4) {
        const auto* s0 = src.data();
        const auto* s1 = s0 + count;
        const auto* s2 = s1 + count;
        const auto* s3 = s2 + count;
        auto* d = dst.data();
        for (size_t i = 0; i < count; ++i) {
            d[4 * i + 0] = s0[i];
            d[4 * i + 1] = s1[i];
            d[4 * i + 2] = s2[i];
            d[4 * i + 3] = s3[i];
        }
    } else {
        for (size_t b = 0; b < elementSize; ++b) {
            const auto* s = src.data() + b * count;
            auto* d = dst.data() + b;
            for (size_t i = 0; i < count; ++i) d[i * elementSize] = s[i];
        }
    }
    // The shuffle filter leaves a trailing partial element untouched
    std::memcpy(dst.data() + shuffled, src.data() + shuffled, src.size() - shuffled);
}

struct Worker {
    Inflater inflate;
    std::vector<std::byte> bufferA;
    std::vector<std::byte> bufferB;

    explicit Worker(size_t chunkBytes) : bufferA(chunkBytes), bufferB(chunkBytes) {}

    /// Undo the filter pipeline for one chunk. Returns the decoded chunk, which may alias @p raw.
    std::span<const std::byte> decode(const ChunkIndex& index, const ChunkIndex::Chunk& chunk,
                                      std::span<const std::byte> raw) {
        std::span<const std::byte> current = raw;
        auto* next = &bufferA;
        for (size_t i = index.filters.size(); i-- > 0;) {
            if (chunk.filterMask & (1u << i)) continue;  // filter was skipped for this chunk
            if (index.filters[i] == H5Z_FILTER_DEFLATE) {
                const size_t size = inflate(current, *next);
                current = std::span<const std::byte>{next->data(), size};
            } else {  // H5Z_FILTER_SHUFFLE
                unshuffle(current, *next, index.elementSize);
                current = std::span<const std::byte>{next->data(), current.size()};
            }
            next = (next == &bufferA) ? &bufferB : &bufferA;
        }
        if (current.size() != index.chunkBytes) {
            throw Exception{SourceContext{}, "Decoded chunk size {} does not match {}",
                            current.size(), index.chunkBytes};
        }
        return current;
    }
};

/// Copy the part of a decoded chunk that intersects the selection into dst
void scatter(const ChunkIndex& index, std::span<const hsize_t> chunkOffset,
             std::span<const std::byte> chunk, std::span<const hsize_t> start,
             std::span<const hsize_t> count, std::span<const size_t> dstStrides,
             std::span<std::byte> dst) {
    const size_t rank = index.rank;
    std::array<hsize_t, maxRank> lo{};
    std::array<hsize_t, maxRank> hi{};
    std::array<size_t, maxRank> chunkStrides{};

    size_t stride = index.elementSize;
    for (size_t d = rank; d-- > 0;) {
        chunkStrides[d] = stride;
        stride *= index.chunkDims[d];
    }
    for (size_t d = 0; d < rank; ++d) {
        lo[d] = std::max(chunkOffset[d], start[d]);
        hi[d] = std::min(chunkOffset[d] + index.chunkDims[d], start[d] + count[d]);
        if (hi[d] <= lo[d]) return;  // no overlap
    }

    const size_t last = rank - 1;
    const size_t rowBytes = (hi[last] - lo[last]) * index.elementSize;
    std::array<hsize_t, maxRank> pos = lo;
    while (true) {
        size_t srcIndex = 0;
        size_t dstIndex = 0;
        for (size_t d = 0; d < rank; ++d) {
            srcIndex += (pos[d] - chunkOffset[d]) * chunkStrides[d];
            dstIndex += (pos[d] - start[d]) * dstStrides[d];
        }
        std::memcpy(dst.data() + dstIndex, chunk.data() + srcIndex, rowBytes);

        // advance the odometer over all but the last dimension
        size_t d = last;
        while (d-- > 0) {
            if (++pos[d] < hi[d]) break;
            pos[d] = lo[d];
            if (d == 0) return;
        }
        if (rank == 1) return;
    }
}

// ----------------------------------------------------------------------------------------------
// Pipeline: one reader thread (the caller) + N decode threads
// ----------------------------------------------------------------------------------------------

struct Run {
    haddr_t begin = 0;
    haddr_t end = 0;
    std::uint32_t firstChunk = 0;  // indices into ChunkedRead::chunks_
    std::uint32_t lastChunk = 0;   // exclusive
    std::vector<std::byte> buffer;
    std::atomic<std::uint32_t> pendingItems{0};
};

struct WorkItem {
    Run* run;
    std::uint32_t firstChunk;
    std::uint32_t lastChunk;
};

class Pipeline {
public:
    explicit Pipeline(size_t maxRunsInFlight) : maxRunsInFlight_{maxRunsInFlight} {}

    // Called by the reader: blocks while too many runs are in flight
    std::unique_ptr<Run> acquireRun() {
        std::unique_lock lock{mutex_};
        runFreed_.wait(lock, [&] { return runsInFlight_ < maxRunsInFlight_ || failed_; });
        if (failed_) return nullptr;
        ++runsInFlight_;
        if (!freeRuns_.empty()) {
            auto run = std::move(freeRuns_.back());
            freeRuns_.pop_back();
            return run;
        }
        return std::make_unique<Run>();
    }

    void submit(std::unique_ptr<Run> run) {
        std::vector<WorkItem> items;
        for (std::uint32_t first = run->firstChunk; first < run->lastChunk;
             first += chunksPerWorkItem) {
            items.push_back({.run = run.get(),
                             .firstChunk = first,
                             .lastChunk = static_cast<std::uint32_t>(
                                 std::min<size_t>(first + chunksPerWorkItem, run->lastChunk))});
        }
        run->pendingItems = static_cast<std::uint32_t>(items.size());
        {
            const std::scoped_lock lock{mutex_};
            activeRuns_.push_back(std::move(run));
            queue_.insert(queue_.end(), items.begin(), items.end());
        }
        workAvailable_.notify_all();
    }

    void finish() {
        {
            const std::scoped_lock lock{mutex_};
            done_ = true;
        }
        workAvailable_.notify_all();
    }

    // Called by the workers
    std::optional<WorkItem> next() {
        std::unique_lock lock{mutex_};
        workAvailable_.wait(lock, [&] { return !queue_.empty() || done_ || failed_; });
        if (queue_.empty() || failed_) return std::nullopt;
        auto item = queue_.front();
        queue_.pop_front();
        return item;
    }

    void itemDone(Run* run) {
        if (run->pendingItems.fetch_sub(1) != 1) return;
        {
            const std::scoped_lock lock{mutex_};
            const auto it = std::ranges::find(activeRuns_, run, &std::unique_ptr<Run>::get);
            if (it != activeRuns_.end()) {
                freeRuns_.push_back(std::move(*it));
                activeRuns_.erase(it);
            }
            --runsInFlight_;
        }
        runFreed_.notify_one();
    }

    void fail(std::exception_ptr error) {
        {
            const std::scoped_lock lock{mutex_};
            if (!error_) error_ = std::move(error);
            failed_ = true;
        }
        workAvailable_.notify_all();
        runFreed_.notify_all();
    }

    bool failed() const { return failed_; }
    void rethrow() const {
        if (error_) std::rethrow_exception(error_);
    }

private:
    const size_t maxRunsInFlight_;
    std::mutex mutex_;
    std::condition_variable workAvailable_;
    std::condition_variable runFreed_;
    std::deque<WorkItem> queue_;
    std::vector<std::unique_ptr<Run>> activeRuns_;
    std::vector<std::unique_ptr<Run>> freeRuns_;
    size_t runsInFlight_ = 0;
    bool done_ = false;
    std::atomic<bool> failed_{false};
    std::exception_ptr error_;
};

void fillWithFillValue(std::span<std::byte> dst, std::span<const std::byte> fill) {
    if (std::ranges::all_of(fill, [](std::byte b) { return b == std::byte{0}; })) {
        std::memset(dst.data(), 0, dst.size());
        return;
    }
    for (size_t i = 0; i + fill.size() <= dst.size(); i += fill.size()) {
        std::memcpy(dst.data() + i, fill.data(), fill.size());
    }
}

}  // namespace

// ----------------------------------------------------------------------------------------------
// Public API
// ----------------------------------------------------------------------------------------------

void setDirectChunkRead(bool enable) { directChunkReadEnabled = enable; }
bool directChunkRead() { return directChunkReadEnabled; }
void setDecodeThreads(unsigned threads) { decodeThreadCount = std::max(1u, threads); }
unsigned decodeThreads() { return decodeThreadCount; }
void clearChunkIndexCache() { indexCache().clear(); }

std::optional<ChunkedRead> ChunkedRead::plan(
    const H5::DataSet& dataset, const std::filesystem::path& file, std::span<const hsize_t> start,
    std::span<const hsize_t> count, std::span<const hsize_t> stride, const DataFormatBase* format) {
    if (!directChunkRead() || !format) return std::nullopt;
    if (std::ranges::any_of(stride, [](hsize_t s) { return s > 1; })) return std::nullopt;

    auto index = getIndex(dataset, file, format);
    if (!index || index->rank != start.size() || index->rank != count.size()) {
        return std::nullopt;
    }
    const size_t rank = index->rank;

    ChunkedRead read;
    read.index_ = index;
    read.file_ = file;
    read.start_.assign(start.begin(), start.end());
    read.count_.assign(count.begin(), count.end());

    // Chunk grid range intersecting the selection
    std::array<hsize_t, maxRank> firstChunk{};
    std::array<hsize_t, maxRank> lastChunk{};
    size_t expected = 1;
    for (size_t d = 0; d < rank; ++d) {
        if (count[d] == 0 || start[d] + count[d] > index->dims[d]) return std::nullopt;
        firstChunk[d] = start[d] / index->chunkDims[d];
        lastChunk[d] = (start[d] + count[d] - 1) / index->chunkDims[d];
        expected *= lastChunk[d] - firstChunk[d] + 1;
    }
    const std::span<const hsize_t> last{lastChunk.data(), rank};

    if (index->linear(last) >= index->watermark) {
        // Scan through the end of the outermost block (e.g. the whole time step) containing
        // the selection, but at least a few selections ahead. Reading a volume slab by slab
        // then needs one scan instead of one per slab, each of which would have to walk the
        // index from the beginning again.
        std::array<hsize_t, maxRank> blockEnd = lastChunk;
        for (size_t d = 1; d < rank; ++d) blockEnd[d] = index->gridDims[d] - 1;
        const size_t stopAfter =
            std::min(index->chunks.size() - 1,
                     std::max(index->linear(std::span<const hsize_t>{blockEnd.data(), rank}),
                              index->linear(last) + 3 * expected));
        scanIndex(dataset.getId(), *index, file, stopAfter);
    }

    // Collect the allocated chunks of the range, row major over the grid range
    read.chunks_.reserve(expected);
    std::array<hsize_t, maxRank> grid = firstChunk;
    for (bool more = true; more;) {
        const size_t linear = index->linear(std::span<const hsize_t>{grid.data(), rank});
        if (index->chunks[linear].allocated()) {
            read.chunks_.push_back(static_cast<std::uint32_t>(linear));
        }
        more = false;
        for (size_t d = rank; d-- > 0;) {
            if (++grid[d] <= lastChunk[d]) {
                more = true;
                break;
            }
            grid[d] = firstChunk[d];
        }
    }
    read.complete_ = read.chunks_.size() == expected;

    // Sort by file address so that reads can be coalesced and are sequential
    std::ranges::sort(read.chunks_, {}, [&](std::uint32_t i) { return index->chunks[i].addr; });
    return read;
}

size_t ChunkedRead::sizeInBytes() const {
    return std::accumulate(count_.begin(), count_.end(), index_->elementSize, std::multiplies<>{});
}

// The reader thread, the decoding workers and the error handling share the pipeline state, the
// complexity comes from the nested lambda and try blocks that need to stay together.
// NOLINTNEXTLINE(readability-function-cognitive-complexity)
void ChunkedRead::execute(std::span<std::byte> dst) const {
    const auto& index = *index_;
    if (dst.size() != sizeInBytes()) {
        throw Exception{SourceContext{}, "Invalid destination buffer size {} bytes, expected {}",
                        dst.size(), sizeInBytes()};
    }
    if (!complete_) fillWithFillValue(dst, index.fill);
    if (chunks_.empty()) return;

    std::vector<size_t> dstStrides(index.rank);
    size_t stride = index.elementSize;
    for (size_t d = index.rank; d-- > 0;) {
        dstStrides[d] = stride;
        stride *= count_[d];
    }

    const unsigned threads = std::clamp(decodeThreads(), 1u, 64u);
    Pipeline pipeline{threads + 2};
    std::vector<std::jthread> workers;
    workers.reserve(threads);
    for (unsigned t = 0; t < threads; ++t) {
        workers.emplace_back([&] {
            try {
                Worker worker{index.chunkBytes};
                std::array<hsize_t, maxRank> grid{};
                std::array<hsize_t, maxRank> offset{};
                while (auto item = pipeline.next()) {
                    for (auto i = item->firstChunk; i < item->lastChunk; ++i) {
                        const auto& chunk = index.chunks[chunks_[i]];
                        const std::span<const std::byte> raw{
                            item->run->buffer.data() + (chunk.addr - item->run->begin),
                            static_cast<size_t>(chunk.size)};
                        index.gridOf(chunks_[i], std::span{grid.data(), index.rank});
                        for (size_t d = 0; d < index.rank; ++d) {
                            offset[d] = grid[d] * index.chunkDims[d];
                        }
                        scatter(index, std::span<const hsize_t>{offset.data(), index.rank},
                                worker.decode(index, chunk, raw), start_, count_, dstStrides, dst);
                    }
                    pipeline.itemDone(item->run);
                }
            } catch (...) {
                pipeline.fail(std::current_exception());
            }
        });
    }

    try {
        const auto start = std::chrono::steady_clock::now();
        const RandomAccessFile file{file_};
        size_t runs = 0;
        size_t bytesRead = 0;
        std::uint32_t i = 0;
        while (i < chunks_.size() && !pipeline.failed()) {
            auto run = pipeline.acquireRun();
            if (!run) break;
            run->firstChunk = i;
            run->begin = index.chunks[chunks_[i]].addr;
            run->end = run->begin + index.chunks[chunks_[i]].size;
            ++i;
            // Coalesce subsequent chunks that are close in the file into one read
            while (i < chunks_.size()) {
                const auto& chunk = index.chunks[chunks_[i]];
                if (chunk.addr > run->end + maxGapBytes) break;
                if (chunk.addr + chunk.size - run->begin > runBytes) break;
                run->end = std::max(run->end, chunk.addr + chunk.size);
                ++i;
            }
            run->lastChunk = i;
            run->buffer.resize(run->end - run->begin);
            file.read(run->begin, run->buffer);
            ++runs;
            bytesRead += run->buffer.size();
            pipeline.submit(std::move(run));
        }
        log::info(
            "HDF5: direct read of {} chunks in {} sequential reads, {:.1f} MB in {} ({} threads)",
            chunks_.size(), runs, static_cast<double>(bytesRead) / 1e6,
            std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() -
                                                                  start),
            threads);
    } catch (...) {
        pipeline.fail(std::current_exception());
    }
    pipeline.finish();
    workers.clear();  // join
    pipeline.rethrow();
}

}  // namespace inviwo::hdf5
