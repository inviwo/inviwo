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

/*
 * Benchmarks for reading HDF5 volumes into RAM and OpenGL textures.
 *
 * Measures, for each input dataset and each HDF5 internal thread count:
 *   Single/{RAM,GL}/{Eager,Lazy}   one time step, Eager = read into VolumeRAM first,
 *                                  Lazy = VolumeHDF converted directly to the target.
 *   Temporal/{RAM,GL}/{Eager,Lazy} N consecutive time steps through the
 *                                  HDF5MultiFileTemporalVolumeLoader, reusing the frame volume.
 *   Temporal/Prefetch              N time steps prefetched concurrently on the application thread
 *                                  pool via TemporalVolume (all HDF5 access is still serialized).
 *
 * Usage: bm-hdf5read [options] [google benchmark flags]
 *   --input=PATH      HDF5 file or a directory of HDF5 files (repeatable). Without any input a
 *                     small synthetic dataset is generated in the temp directory.
 *   --dataset=PATH    dataset path inside the file(s), paired with --input by position, the last
 *                     one is reused. Defaults to the largest dataset of rank >= 3.
 *   --include=REGEX   only use files in a directory matching the regex
 *   --time-dim=N      column major index of the time dimension (default: last)
 *   --frames=N        number of time steps in the Temporal benchmarks (default 4)
 *   --threads=A,B,..  decompression thread counts to test (default: 1,4,8,hardware concurrency)
 *   --direct=0|1|both read chunks directly, bypassing HDF5 (1), through HDF5 (0), or both
 *   --pool=N          size of the application thread pool used by Temporal/Prefetch (default 4)
 *
 * Each case is run for every combination of thread count and direct/HDF5 reading. With direct
 * reading the thread count is the number of decode threads of ChunkedRead, otherwise it is the
 * size of the HDF5 internal thread pool (HDF5 >= 2.3.0).
 *
 * Results are on a warm OS file cache unless the inputs exceed the available memory.
 */

#ifdef _MSC_VER
#pragma comment(linker, "/SUBSYSTEM:CONSOLE")
#endif

#include <inviwo/core/common/inviwoapplication.h>
#include <inviwo/core/common/inviwomodulefactoryobject.h>
#include <inviwo/core/common/coremodulesharedlibrary.h>
#include <inviwo/core/datastructures/volume/volume.h>
#include <inviwo/core/datastructures/volume/volumeram.h>
#include <inviwo/core/datastructures/volume/temporalvolume.h>
#include <inviwo/core/util/logcentral.h>
#include <inviwo/core/util/consolelogger.h>
#include <inviwo/core/util/filesystem.h>
#include <inviwo/core/util/rendercontext.h>
#include <inviwo/core/util/exception.h>
#include <inviwo/core/util/glmvec.h>
#include <inviwo/core/util/glmfmt.h>

#include <modules/base/basemodulesharedlibrary.h>
#include <modules/json/jsonmodulesharedlibrary.h>
#include <modules/brushingandlinking/brushingandlinkingmodulesharedlibrary.h>
#include <inviwo/dataframe/dataframemodulesharedlibrary.h>
#include <modules/hdf5/hdf5modulesharedlibrary.h>
#include <modules/opengl/openglmodulesharedlibrary.h>
#include <modules/glfw/glfwmodulesharedlibrary.h>
#include <inviwo/hdf5gl/hdf5glmodulesharedlibrary.h>

#include <modules/hdf5/datastructures/hdf5handle.h>
#include <modules/hdf5/datastructures/hdf5path.h>
#include <modules/hdf5/datastructures/hdf5selection.h>
#include <modules/hdf5/hdf5read.h>
#include <modules/hdf5/hdf5settings.h>
#include <modules/hdf5/hdf5chunkedread.h>
#include <modules/hdf5/hdf5utils.h>
#include <modules/hdf5/hdf5multifiletemporalvolumeloader.h>

#include <modules/opengl/inviwoopengl.h>
#include <modules/opengl/volume/volumegl.h>

#include <algorithm>
#include <charconv>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <memory>
#include <mutex>
#include <optional>
#include <ranges>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

#include <fmt/format.h>
#include <fmt/std.h>
#include <fmt/ranges.h>

#include <warn/push>
#include <warn/ignore/all>
#include <benchmark/benchmark.h>
#include <H5Cpp.h>
#include <warn/pop>

namespace inviwo::hdf5 {

namespace {

enum class Target : std::uint8_t { RAM, GL };

constexpr std::string_view toString(Target target) { return target == Target::RAM ? "RAM" : "GL"; }
constexpr std::string_view toString(Loading loading) {
    return loading == Loading::Eager ? "Eager" : "Lazy";
}

struct Input {
    std::filesystem::path path;
    std::optional<std::string> dataset;
};

struct Options {
    std::vector<Input> inputs;
    std::optional<std::string> include;
    std::optional<size_t> timeDim;
    size_t frames = 4;
    std::vector<unsigned> threads;
    std::vector<bool> direct{false, true};
    size_t poolSize = 4;
    LogVerbosity verbosity = LogVerbosity::Warn;
};

/// A resolved input: the files, the dataset and the selections used by the benchmarks.
struct Case {
    std::string label;
    std::vector<std::filesystem::path> files;
    Path dataset;
    std::vector<Selection> singleSelection;    // column major, first time step only
    std::vector<Selection> temporalSelection;  // column major, all time steps
    size_t timeDim = 0;
    size_t rank = 0;
    size3_t dims{};
    size_t frameBytes = 0;
    size_t frames = 1;
    std::string description;
};

void printUsage() {
    fmt::print(
        "Usage: bm-hdf5read [options] [google benchmark flags]\n"
        "  --input=PATH      HDF5 file or directory of HDF5 files (repeatable)\n"
        "  --dataset=PATH    dataset path inside the file(s), paired with --input by position\n"
        "  --include=REGEX   only use files in a directory matching the regex\n"
        "  --time-dim=N      column major index of the time dimension (default: last)\n"
        "  --frames=N        time steps per Temporal benchmark iteration (default 4)\n"
        "  --threads=A,B,..  decompression thread counts to test\n"
        "  --direct=0|1|both read chunks directly (1) or through HDF5 (0), default both\n"
        "  --pool=N          application thread pool size for Temporal/Prefetch (default 4)\n"
        "  --log=info|warn   log verbosity, info shows e.g. chunk index timings (default warn)\n"
        "Without --input a synthetic dataset is generated in the temp directory.\n\n");
}

template <typename T>
T parseNumber(std::string_view str, std::string_view flag) {
    T value{};
    const auto [ptr, ec] = std::from_chars(str.data(), str.data() + str.size(), value);
    if (ec != std::errc{} || ptr != str.data() + str.size()) {
        throw Exception{SourceContext{}, "Invalid value '{}' for {}", str, flag};
    }
    return value;
}

std::vector<unsigned> parseThreads(std::string_view str) {
    std::vector<unsigned> result;
    for (const auto part : std::views::split(str, ',')) {
        const std::string_view item{part.begin(), part.end()};
        if (!item.empty()) result.push_back(parseNumber<unsigned>(item, "--threads"));
    }
    return result;
}

std::vector<unsigned> defaultThreads() {
    const unsigned hw = std::max(1u, std::thread::hardware_concurrency());
    std::vector<unsigned> result{1u, 4u, 8u, hw};
    std::erase_if(result, [hw](unsigned n) { return n > hw; });
    std::ranges::sort(result);
    const auto dup = std::ranges::unique(result);
    result.erase(dup.begin(), dup.end());
    return result;
}

/// Extract our own flags from argv, leaving everything else for google benchmark.
// A flat chain of flag checks, splitting it up would not make it easier to read.
// NOLINTNEXTLINE(readability-function-cognitive-complexity)
Options parseOptions(int& argc, char** argv) {
    Options options;
    std::vector<std::string> datasets;
    std::vector<char*> remaining{argv[0]};

    for (int i = 1; i < argc; ++i) {
        const std::string_view arg{argv[i]};
        const auto value = [&](std::string_view flag) -> std::optional<std::string_view> {
            if (arg.starts_with(flag) && arg.size() > flag.size() && arg[flag.size()] == '=') {
                return arg.substr(flag.size() + 1);
            }
            return std::nullopt;
        };

        if (const auto input = value("--input")) {
            options.inputs.push_back(Input{.path = std::filesystem::path{*input}, .dataset = {}});
        } else if (const auto dataset = value("--dataset")) {
            datasets.emplace_back(*dataset);
        } else if (const auto include = value("--include")) {
            options.include = std::string{*include};
        } else if (const auto timeDim = value("--time-dim")) {
            options.timeDim = parseNumber<size_t>(*timeDim, "--time-dim");
        } else if (const auto frames = value("--frames")) {
            options.frames = std::max<size_t>(1, parseNumber<size_t>(*frames, "--frames"));
        } else if (const auto threads = value("--threads")) {
            options.threads = parseThreads(*threads);
        } else if (const auto direct = value("--direct")) {
            if (*direct == "0") {
                options.direct = {false};
            } else if (*direct == "1") {
                options.direct = {true};
            } else if (*direct != "both") {
                throw Exception{SourceContext{}, "Invalid value '{}' for --direct", *direct};
            }
        } else if (const auto pool = value("--pool")) {
            options.poolSize = parseNumber<size_t>(*pool, "--pool");
        } else if (const auto log = value("--log")) {
            options.verbosity = *log == "info" ? LogVerbosity::Info : LogVerbosity::Warn;
        } else if (arg == "--help" || arg == "-h") {
            printUsage();
            remaining.push_back(argv[i]);  // let google benchmark print its flags too
        } else {
            remaining.push_back(argv[i]);
        }
    }

    for (size_t i = 0; i < options.inputs.size() && !datasets.empty(); ++i) {
        options.inputs[i].dataset = datasets[std::min(i, datasets.size() - 1)];
    }
    if (options.threads.empty()) options.threads = defaultThreads();

    argc = static_cast<int>(remaining.size());
    std::ranges::copy(remaining, argv);
    return options;
}

/// Writes a small 4D float dataset with the same layout as typical netCDF4 model output:
/// row major [t, z, y, x], chunks [1, 1, 100, 100], shuffle + deflate level 1.
std::filesystem::path createSyntheticFile() {
    const auto dir = std::filesystem::temp_directory_path() / "inviwo-hdf5-benchmark";
    const auto file = dir / "synthetic.h5";
    if (std::filesystem::exists(file)) return file;
    std::filesystem::create_directories(dir);

    constexpr std::array<hsize_t, 4> dims{4, 32, 512, 512};
    constexpr std::array<hsize_t, 4> chunk{1, 1, 100, 100};
    fmt::print("Creating synthetic dataset {} [{}]\n", file, fmt::join(dims, " x "));

    const H5::H5File h5file(file.generic_string(), H5F_ACC_TRUNC);
    const H5::DataSpace space(4, dims.data());
    const H5::DSetCreatPropList dcpl;
    dcpl.setChunk(4, chunk.data());
    dcpl.setShuffle();
    dcpl.setDeflate(1);
    const auto dataset = h5file.createDataSet("data", H5::PredType::IEEE_F32LE, space, dcpl);

    std::vector<float> slab(dims[2] * dims[3]);
    const std::array<hsize_t, 4> count{1, 1, dims[2], dims[3]};
    const H5::DataSpace memSpace(4, count.data());
    for (hsize_t t = 0; t < dims[0]; ++t) {
        for (hsize_t z = 0; z < dims[1]; ++z) {
            for (hsize_t y = 0; y < dims[2]; ++y) {
                for (hsize_t x = 0; x < dims[3]; ++x) {
                    const auto smooth = std::sin(0.01 * static_cast<double>(x + 10 * t)) *
                                        std::cos(0.013 * static_cast<double>(y + 5 * z));
                    const auto noise = static_cast<double>((x * 7 + y * 13 + z) % 17) * 0.001;
                    slab[y * dims[3] + x] = static_cast<float>(10.0 * smooth + noise);
                }
            }
            const std::array<hsize_t, 4> start{t, z, 0, 0};
            space.selectHyperslab(H5S_SELECT_SET, count.data(), start.data());
            dataset.write(slab.data(), H5::PredType::NATIVE_FLOAT, memSpace, space);
        }
    }
    return file;
}

std::vector<std::filesystem::path> resolveFiles(const Input& input, const Options& options) {
    if (std::filesystem::is_directory(input.path)) {
        auto files =
            filesystem::getFilesInFolder(input.path, options.include, std::nullopt)
                .or_else(
                    [&](std::string_view error)
                        -> std::expected<std::vector<std::filesystem::path>, std::string_view> {
                        throw Exception{SourceContext{}, "{}: {}", input.path, error};
                    })
                .value();
        std::ranges::sort(files);
        if (files.empty()) {
            throw Exception{SourceContext{}, "No files found in {}", input.path};
        }
        return files;
    }
    if (!std::filesystem::is_regular_file(input.path)) {
        throw Exception{SourceContext{}, "Input {} does not exist", input.path};
    }
    return {input.path};
}

DataSetInfo selectDataSet(const Handle& handle, const std::optional<std::string>& name) {
    auto datasets = util::getDataSets(handle);
    if (name) {
        const auto wanted = Path{*name}.toString();
        const auto it = std::ranges::find_if(
            datasets, [&](const DataSetInfo& info) { return info.path.toString() == wanted; });
        if (it == datasets.end()) {
            throw Exception{SourceContext{}, "Dataset '{}' not found in {}", *name,
                            handle.getFilename()};
        }
        return *it;
    }
    std::erase_if(datasets, [](const DataSetInfo& info) { return info.dimensions.size() < 3; });
    if (datasets.empty()) {
        throw Exception{SourceContext{}, "No dataset of rank >= 3 found in {}",
                        handle.getFilename()};
    }
    return *std::ranges::max_element(datasets, {}, [](const DataSetInfo& info) {
        return std::ranges::fold_left(info.dimensions, size_t{1}, std::multiplies{});
    });
}

Case resolveCase(const Input& input, const Options& options) {
    const std::scoped_lock lock{Handle::globalMutex()};

    Case c;
    c.files = resolveFiles(input, options);
    c.label = std::filesystem::is_directory(input.path) ? input.path.filename().string()
                                                        : input.path.stem().string();
    if (c.label.empty()) c.label = input.path.parent_path().filename().string();

    const Handle root{c.files.front()};
    const auto info = selectDataSet(root, input.dataset);
    c.dataset = info.path;
    c.rank = info.dimensions.size();

    // Column major selections: [X, Y, Z, extra...], all extra dims fixed to their first index
    // except the time dimension in the temporal selection.
    c.singleSelection.assign(c.rank, Selection{.start = 0, .count = 0, .stride = 1});
    for (size_t i = 3; i < c.rank; ++i) c.singleSelection[i].count = 1;
    c.temporalSelection = c.singleSelection;
    if (c.rank > 3) {
        c.timeDim = options.timeDim.value_or(c.rank - 1);
        if (c.timeDim < 3 || c.timeDim >= c.rank) {
            throw Exception{SourceContext{}, "Time dimension {} out of range [3, {})", c.timeDim,
                            c.rank};
        }
        c.temporalSelection[c.timeDim].count = 0;
    }

    const auto config = getVolumeConfig(root + c.dataset, c.singleSelection, VolumeConfig{});
    c.dims = config.dimensions.value_or(VolumeConfig::defaultDimensions);
    const auto* format = DataFormatBase::get(config.formatId.value_or(DataFormatId::Float32));
    c.frameBytes = glm::compMul(c.dims) * format->getSizeInBytes();

    if (c.rank > 3) {
        const HDF5MultiFileTemporalVolumeLoader loader{c.files,   c.dataset,    c.temporalSelection,
                                                       c.timeDim, Seconds{1.0}, VolumeConfig{}};
        c.frames = loader.size();
    }

    c.description =
        fmt::format("{}: {} file(s), dataset {} {} [{}], frame {} ({:.1f} MB), {} frame(s)",
                    c.label, c.files.size(), c.dataset.toString(), format->getString(),
                    fmt::join(info.getColumnMajorDimensions(), " x "), c.dims,
                    static_cast<double>(c.frameBytes) / 1e6, c.frames);
    return c;
}

// Apply the benchmark arguments: range(0) = decompression threads, range(1) = direct chunk read
void configureRead(benchmark::State& state) {
    const auto threads = static_cast<unsigned>(state.range(0));
    const bool direct = state.range(1) != 0;
    const std::scoped_lock lock{Handle::globalMutex()};
    setDirectChunkRead(direct);
    const bool internal = setInternalThreads(threads <= 1 ? 0 : threads);
    if (!direct && threads > 1 && !internal) {
        state.SkipWithError("HDF5 internal threads not supported");
    }
}

Handle openDataset(const Case& c) {
    const std::scoped_lock lock{Handle::globalMutex()};
    return Handle{c.files.front()} + c.dataset;
}

void materialize(Volume& volume, Target target) {
    if (target == Target::GL) {
        volume.getRepresentation<VolumeGL>();
        glFinish();
    } else {
        volume.getRepresentation<VolumeRAM>();
    }
}

void bmSingle(benchmark::State& state, const Case& c, Target target, Loading loading) {
    configureRead(state);
    const auto handle = openDataset(c);

    // The loop variable is only there to drive the google benchmark iteration.
    // NOLINTNEXTLINE(clang-analyzer-deadcode.DeadStores)
    for (auto _ : state) {
        auto volume = getVolumeAtPathAsType(
            handle, c.singleSelection, VolumeConfig{},
            [](const VolumeConfig& cfg) { return std::make_shared<Volume>(cfg); }, loading);
        materialize(*volume, target);
        benchmark::DoNotOptimize(volume);

        state.PauseTiming();
        volume.reset();
        state.ResumeTiming();
    }
    state.SetBytesProcessed(static_cast<int64_t>(state.iterations() * c.frameBytes));
}

std::unique_ptr<HDF5MultiFileTemporalVolumeLoader> makeLoader(const Case& c, Loading loading) {
    return std::make_unique<HDF5MultiFileTemporalVolumeLoader>(
        c.files, c.dataset, c.temporalSelection, c.timeDim, Seconds{1.0}, VolumeConfig{}, loading);
}

void bmTemporal(benchmark::State& state, const Case& c, Target target, Loading loading,
                size_t frames) {
    configureRead(state);
    const auto loader = makeLoader(c, loading);
    frames = std::min(frames, loader->size());

    // The loop variable is only there to drive the google benchmark iteration.
    // NOLINTNEXTLINE(clang-analyzer-deadcode.DeadStores)
    for (auto _ : state) {
        std::shared_ptr<Volume> volume;
        for (size_t i = 0; i < frames; ++i) {
            volume = loader->load(i, std::move(volume), std::stop_token{});
            materialize(*volume, target);
        }
        benchmark::DoNotOptimize(volume);

        state.PauseTiming();
        volume.reset();
        state.ResumeTiming();
    }
    state.counters.insert_or_assign("frames", static_cast<double>(frames));
    state.SetBytesProcessed(static_cast<int64_t>(state.iterations() * frames * c.frameBytes));
}

void bmPrefetch(benchmark::State& state, const Case& c, size_t frames) {
    configureRead(state);
    frames = std::min(frames, makeLoader(c, Loading::Eager)->size());

    // The loop variable is only there to drive the google benchmark iteration.
    // NOLINTNEXTLINE(clang-analyzer-deadcode.DeadStores)
    for (auto _ : state) {
        TemporalVolume temporal{makeLoader(c, Loading::Eager), frames + 1};
        for (size_t i = 0; i < frames; ++i) temporal.prefetch(i);
        for (size_t i = 0; i < frames; ++i) {
            auto volume = temporal.get(i);
            benchmark::DoNotOptimize(volume);
        }

        state.PauseTiming();
        temporal.clearCache();
        state.ResumeTiming();
    }
    state.counters.insert_or_assign("frames", static_cast<double>(frames));
    state.SetBytesProcessed(static_cast<int64_t>(state.iterations() * frames * c.frameBytes));
}

void registerBenchmarks(const Case& c, const Options& options) {
    const auto configure = [&](benchmark::Benchmark* bm) {
        bm->ArgNames({"threads", "direct"})->Unit(benchmark::kMillisecond)->UseRealTime();
        for (const auto direct : options.direct) {
            for (const auto threads : options.threads) {
                bm->Args({static_cast<int64_t>(threads), direct ? 1 : 0});
            }
        }
    };

    for (const auto target : {Target::RAM, Target::GL}) {
        for (const auto loading : {Loading::Eager, Loading::Lazy}) {
            configure(benchmark::RegisterBenchmark(
                fmt::format("{}/Single/{}/{}", c.label, toString(target), toString(loading)),
                [c, target, loading](benchmark::State& state) {
                    bmSingle(state, c, target, loading);
                }));
        }
    }

    if (c.rank < 4) return;

    for (const auto target : {Target::RAM, Target::GL}) {
        for (const auto loading : {Loading::Eager, Loading::Lazy}) {
            configure(benchmark::RegisterBenchmark(
                fmt::format("{}/Temporal/{}/{}", c.label, toString(target), toString(loading)),
                [c, target, loading, frames = options.frames](benchmark::State& state) {
                    bmTemporal(state, c, target, loading, frames);
                }));
        }
    }
    configure(benchmark::RegisterBenchmark(
        fmt::format("{}/Temporal/Prefetch", c.label),
        [c, frames = options.frames](benchmark::State& state) { bmPrefetch(state, c, frames); }));
}

std::vector<std::unique_ptr<InviwoModuleFactoryObject>> moduleList() {
    std::vector<std::unique_ptr<InviwoModuleFactoryObject>> modules;
    modules.emplace_back(createInviwoCore());
    modules.emplace_back(createBaseModule());
    modules.emplace_back(createJSONModule());
    modules.emplace_back(createBrushingAndLinkingModule());
    modules.emplace_back(createDataFrameModule());
    modules.emplace_back(createHDF5Module());
    modules.emplace_back(createOpenGLModule());
    modules.emplace_back(createGLFWModule());
    modules.emplace_back(createHDF5GLModule());
    return modules;
}

int run(int argc, char** argv) {
    LogCentral logCentral;
    LogCentral::init(&logCentral);
    const auto logger = std::make_shared<ConsoleLogger>();
    logCentral.registerLogger(logger);
    logCentral.setVerbosity(LogVerbosity::Warn);

    auto options = parseOptions(argc, argv);
    benchmark::Initialize(&argc, argv);
    if (benchmark::ReportUnrecognizedArguments(argc, argv)) return 1;

    InviwoApplication app("Inviwo-HDF5-Benchmarks");
    app.registerModules(moduleList());
    app.resizePool(options.poolSize);
    RenderContext::getPtr()->activateDefaultRenderContext();
    logCentral.setVerbosity(options.verbosity);

    if (options.inputs.empty()) {
        options.inputs.push_back(Input{.path = createSyntheticFile(), .dataset = {}});
    }

    std::vector<Case> cases;
    for (const auto& input : options.inputs) {
        cases.push_back(resolveCase(input, options));
        fmt::print("{}\n", cases.back().description);
    }
    fmt::print(
        "HDF5 {}.{}.{} (internal threads {}), threads: {}, direct: {}, pool size: {}, temporal "
        "frames: {}\n\n",
        H5_VERS_MAJOR, H5_VERS_MINOR, H5_VERS_RELEASE,
        supportsInternalThreads() ? "supported" : "not supported", fmt::join(options.threads, ","),
        fmt::join(options.direct | std::views::transform([](bool b) { return b ? 1 : 0; }), ","),
        app.getPoolSize(), options.frames);

    for (const auto& c : cases) registerBenchmarks(c, options);

    benchmark::RunSpecifiedBenchmarks();
    benchmark::Shutdown();

    {
        const std::scoped_lock lock{Handle::globalMutex()};
        setInternalThreads(0);
    }
    app.resizePool(0);
    return 0;
}

}  // namespace

}  // namespace inviwo::hdf5

int main(int argc, char** argv) try {
    return inviwo::hdf5::run(argc, argv);
} catch (const inviwo::Exception& e) {
    fmt::print(stderr, "Error: {}\n", e.getMessage());
    return 1;
} catch (const H5::Exception& e) {
    fmt::print(stderr, "HDF5 error: {}\n", e.getDetailMsg());
    return 1;
} catch (const std::exception& e) {
    fmt::print(stderr, "Error: {}\n", e.what());
    return 1;
}
