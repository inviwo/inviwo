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
#include <modules/hdf5/hdf5read.h>
#include <modules/hdf5/datastructures/hdf5handle.h>
#include <modules/hdf5/datastructures/hdf5path.h>
#include <modules/hdf5/datastructures/hdf5selection.h>
#include <modules/hdf5/datastructures/volumehdf.h>

#include <inviwo/core/util/formats.h>
#include <inviwo/core/util/exception.h>
#include <inviwo/core/util/glm.h>

#include <warn/push>
#include <warn/ignore/all>
#include <gtest/gtest.h>
#include <H5Cpp.h>
#include <warn/pop>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstring>
#include <filesystem>
#include <mutex>
#include <vector>

namespace inviwo::hdf5 {

namespace {

// Row major [t, z, y, x], chunks [1, 2, 16, 16] so that there are partial edge chunks along
// every axis and chunks spanning two z slices.
constexpr hsize_t nt = 3;
constexpr hsize_t nz = 5;
constexpr hsize_t ny = 37;
constexpr hsize_t nx = 51;
constexpr std::array<hsize_t, 4> dims{nt, nz, ny, nx};
constexpr std::array<hsize_t, 4> chunkDims{1, 2, 16, 16};
constexpr float fillValue = -12345.0f;

template <typename T>
std::vector<T> makeData(hsize_t steps) {
    std::vector<T> data(steps * nz * ny * nx);
    for (size_t i = 0; i < data.size(); ++i) {
        // mix of smooth and noisy so that some chunks compress and the values are distinct
        const auto step = i / 1000;
        data[i] = static_cast<T>((i * 7919) % 10007) + static_cast<T>(step);
    }
    return data;
}

// Writes the first @p writtenSteps time steps of the dataset, leaving the remaining chunks
// unallocated so they read back as the fill value.
void writeFile(const std::filesystem::path& path, bool shuffle, bool deflate,
               hsize_t writtenSteps) {
    const H5::H5File file(path.generic_string(), H5F_ACC_TRUNC);
    const auto group = file.createGroup("/data");

    const H5::DSetCreatPropList dcpl;
    dcpl.setChunk(4, chunkDims.data());
    if (shuffle) dcpl.setShuffle();
    if (deflate) dcpl.setDeflate(1);
    dcpl.setFillValue(H5::PredType::NATIVE_FLOAT, &fillValue);

    const H5::DataSpace space(4, dims.data());
    const auto dataset = group.createDataSet("field", H5::PredType::NATIVE_FLOAT, space, dcpl);

    const auto data = makeData<float>(writtenSteps);
    const std::array<hsize_t, 4> count{writtenSteps, nz, ny, nx};
    const std::array<hsize_t, 4> start{0, 0, 0, 0};
    const H5::DataSpace memSpace(4, count.data());
    space.selectHyperslab(H5S_SELECT_SET, count.data(), start.data());
    dataset.write(data.data(), H5::PredType::NATIVE_FLOAT, memSpace, space);

    // A second dataset of a different type without filters, chunk edge aligned
    const H5::DSetCreatPropList dcpl16;
    const std::array<hsize_t, 4> chunk16{1, 1, ny, nx};
    dcpl16.setChunk(4, chunk16.data());
    const auto dataset16 =
        group.createDataSet("field16", H5::PredType::NATIVE_UINT16, space, dcpl16);
    const auto data16 = makeData<std::uint16_t>(nt);
    dataset16.write(data16.data(), H5::PredType::NATIVE_UINT16);
}

std::vector<Selection> fullSelection(size_t t) {
    return {Selection{.start = 0, .count = 0, .stride = 1},
            Selection{.start = 0, .count = 0, .stride = 1},
            Selection{.start = 0, .count = 0, .stride = 1},
            Selection{.start = t, .count = 1, .stride = 1}};
}

class ChunkedReadTest : public ::testing::TestWithParam<std::tuple<bool, bool>> {
protected:
    void SetUp() override {
        dir = std::filesystem::temp_directory_path() / "inviwo-hdf5-chunkedread-unittest";
        std::filesystem::create_directories(dir);
        file = dir / "chunked.h5";
        const auto [shuffle, deflate] = GetParam();
        writeFile(file, shuffle, deflate, nt - 1);
        clearChunkIndexCache();
        setDecodeThreads(3);
    }
    void TearDown() override {
        setDirectChunkRead(true);
        std::error_code ec;
        std::filesystem::remove_all(dir, ec);
    }

    Handle handle(std::string_view name = "/data/field") const {
        const std::scoped_lock lock{Handle::globalMutex()};
        return Handle{file} + Path{name};
    }

    // Read @p selection both through HDF5 and through the direct chunk reader
    template <typename T>
    std::pair<std::vector<T>, std::vector<T>> readBoth(const Handle& h,
                                                       const std::vector<Selection>& selection,
                                                       size3_t dims) const {
        const auto* format = DataFormat<T>::get();
        std::vector<T> reference(glm::compMul(dims));
        std::vector<T> direct(glm::compMul(dims));

        setDirectChunkRead(false);
        readVolumeData(h, selection, dims, format, std::as_writable_bytes(std::span{reference}));
        setDirectChunkRead(true);
        readVolumeData(h, selection, dims, format, std::as_writable_bytes(std::span{direct}));
        return {reference, direct};
    }

    std::filesystem::path dir;
    std::filesystem::path file;
};

}  // namespace

// The gtest EXPECT/ADD_FAILURE macros expand to branches which count towards the complexity.
// NOLINTNEXTLINE(readability-function-cognitive-complexity)
TEST_P(ChunkedReadTest, PlansDirectReadForSupportedDataset) {
    const auto h = handle();
    const std::scoped_lock lock{Handle::globalMutex()};
    const auto dataset = h.open();

    const std::array<hsize_t, 4> start{0, 0, 0, 0};
    const std::array<hsize_t, 4> count{1, nz, ny, nx};
    const std::array<hsize_t, 4> stride{1, 1, 1, 1};

    const auto plan =
        ChunkedRead::plan(dataset, file, start, count, stride, DataFormat<float>::get());
    if (!plan) {
        ADD_FAILURE() << "Expected a direct read plan";
        return;
    }
    EXPECT_TRUE(plan->complete());
    EXPECT_EQ(plan->numChunks(), 3u * 3u * 4u);  // ceil(5/2) * ceil(37/16) * ceil(51/16)
    EXPECT_EQ(plan->sizeInBytes(), nz * ny * nx * sizeof(float));

    // Type conversion is not supported
    EXPECT_FALSE(ChunkedRead::plan(dataset, file, start, count, stride, DataFormat<double>::get()));

    // Strided selections are not supported
    const std::array<hsize_t, 4> stride2{1, 1, 2, 1};
    EXPECT_FALSE(ChunkedRead::plan(dataset, file, start, count, stride2, DataFormat<float>::get()));

    // The last time step was never written
    const std::array<hsize_t, 4> startLast{nt - 1, 0, 0, 0};
    const auto missing =
        ChunkedRead::plan(dataset, file, startLast, count, stride, DataFormat<float>::get());
    if (!missing) {
        ADD_FAILURE() << "Expected a direct read plan for unallocated chunks";
        return;
    }
    EXPECT_FALSE(missing->complete());
    EXPECT_EQ(missing->numChunks(), 0u);
}

TEST_P(ChunkedReadTest, FullTimeStepMatchesHDF5) {
    const auto h = handle();
    const auto [reference, direct] = readBoth<float>(h, fullSelection(1), size3_t{nx, ny, nz});
    EXPECT_EQ(reference, direct);
    EXPECT_NE(reference[17], fillValue);
}

TEST_P(ChunkedReadTest, SubVolumeMatchesHDF5) {
    const auto h = handle();
    // offsets and extents that are not aligned to the chunk grid
    const std::vector<Selection> selection{Selection{.start = 5, .count = 30, .stride = 1},
                                           Selection{.start = 3, .count = 20, .stride = 1},
                                           Selection{.start = 1, .count = 3, .stride = 1},
                                           Selection{.start = 0, .count = 1, .stride = 1}};
    const auto [reference, direct] = readBoth<float>(h, selection, size3_t{30, 20, 3});
    EXPECT_EQ(reference, direct);
}

TEST_P(ChunkedReadTest, SingleSliceMatchesHDF5) {
    const auto h = handle();
    const std::vector<Selection> selection{Selection{.start = 0, .count = 0, .stride = 1},
                                           Selection{.start = 0, .count = 0, .stride = 1},
                                           Selection{.start = 3, .count = 1, .stride = 1},
                                           Selection{.start = 1, .count = 1, .stride = 1}};
    const auto [reference, direct] = readBoth<float>(h, selection, size3_t{nx, ny, 1});
    EXPECT_EQ(reference, direct);
}

TEST_P(ChunkedReadTest, UnallocatedChunksReadAsFillValue) {
    const auto h = handle();
    const auto [reference, direct] = readBoth<float>(h, fullSelection(nt - 1), size3_t{nx, ny, nz});
    EXPECT_EQ(reference, direct);
    EXPECT_TRUE(std::ranges::all_of(direct, [](float v) { return v == fillValue; }));
}

TEST_P(ChunkedReadTest, StridedSelectionFallsBack) {
    const auto h = handle();
    const std::vector<Selection> selection{Selection{.start = 1, .count = 20, .stride = 2},
                                           Selection{.start = 0, .count = 10, .stride = 3},
                                           Selection{.start = 0, .count = 0, .stride = 1},
                                           Selection{.start = 0, .count = 1, .stride = 1}};
    const auto [reference, direct] = readBoth<float>(h, selection, size3_t{20, 10, nz});
    EXPECT_EQ(reference, direct);
}

TEST_P(ChunkedReadTest, UnfilteredIntegerDataset) {
    const auto h = handle("/data/field16");
    const auto [reference, direct] =
        readBoth<std::uint16_t>(h, fullSelection(2), size3_t{nx, ny, nz});
    EXPECT_EQ(reference, direct);
}

// The gtest EXPECT/ADD_FAILURE macros expand to branches which count towards the complexity.
// NOLINTNEXTLINE(readability-function-cognitive-complexity)
TEST_P(ChunkedReadTest, VolumeHDFSlabsMatchFullRead) {
    const auto h = handle();
    const VolumeHDF repr{h, fullSelection(0)};
    const auto chunks = repr.getChunkDimensions();
    if (!chunks) {
        ADD_FAILURE() << "Expected chunk dimensions";
        return;
    }
    EXPECT_EQ(*chunks, size3_t(16, 16, 2));

    std::vector<float> full(nx * ny * nz);
    repr.readInto(std::as_writable_bytes(std::span{full}));

    std::vector<float> slabs(nx * ny * nz);
    const size_t slab = 2;
    for (size_t z = 0; z < nz; z += slab) {
        const size_t count = std::min(slab, static_cast<size_t>(nz) - z);
        repr.readInto(
            std::as_writable_bytes(std::span{slabs}.subspan(z * nx * ny, count * nx * ny)),
            repr.getDataFormat(), z, count);
    }
    EXPECT_EQ(full, slabs);
    EXPECT_THROW(
        repr.readInto(std::as_writable_bytes(std::span{slabs}), repr.getDataFormat(), nz - 1, 2),
        Exception);
}

namespace {
std::string paramName(const ::testing::TestParamInfo<std::tuple<bool, bool>>& info) {
    const auto [shuffle, deflate] = info.param;
    return std::string{shuffle ? "Shuffle" : "NoShuffle"} + (deflate ? "Deflate" : "NoDeflate");
}
}  // namespace

INSTANTIATE_TEST_SUITE_P(Filters, ChunkedReadTest,
                         ::testing::Values(std::tuple{false, false}, std::tuple{true, false},
                                           std::tuple{false, true}, std::tuple{true, true}),
                         paramName);

}  // namespace inviwo::hdf5
