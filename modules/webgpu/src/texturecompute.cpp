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

#include <inviwo/webgpu/image/layercompute.h>
#include <inviwo/webgpu/image/layerwebgpu.h>
#include <inviwo/webgpu/volume/volumecompute.h>
#include <inviwo/webgpu/volume/volumewebgpu.h>

#include "allocation.h"

#include <inviwo/core/algorithm/histogram1d.h>
#include <inviwo/core/util/exception.h>
#include <inviwo/core/util/threadutil.h>
#include <fmt/format.h>

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstring>
#include <numeric>
#include <string>

namespace inviwo::webgpu {

wgpu::ComputePipeline computePipeline(Device& state, std::string_view label,
                                      const std::string& code) {
    auto& cache = state.computePipelines;
    if (const auto it = cache.find(code); it != cache.end()) return it->second;
    state.device.PushErrorScope(wgpu::ErrorFilter::Validation);
    wgpu::ShaderSourceWGSL source{};
    source.code = std::string_view{code};
    wgpu::ShaderModuleDescriptor shader{};
    shader.label = label;
    shader.nextInChain = &source;
    wgpu::ComputePipelineDescriptor desc{};
    desc.label = label;
    desc.compute.module = state.device.CreateShaderModule(&shader);
    desc.compute.entryPoint = "main";
    auto result = state.device.CreateComputePipeline(&desc);
    state.checkValidation(label);
    // The full assembled source includes all layout and sample-type decisions.
    if (cache.size() >= 64) cache.erase(cache.begin());
    cache.emplace(code, result);
    ++state.stats.computePipelines;
    return result;
}

namespace {

wgpu::Buffer makeBuffer(Device& state, std::string_view label, wgpu::BufferUsage usage,
                        size_t size) {
    wgpu::BufferDescriptor desc{};
    desc.label = label;
    desc.usage = usage;
    desc.size = size;
    return state.device.CreateBuffer(&desc);
}

void encode(Device& state, const wgpu::CommandEncoder& encoder, std::string_view label,
            const wgpu::ComputePipeline& program, std::span<const wgpu::BindGroupEntry> entries,
            size3_t dims, size3_t group = {4, 4, 4}) {
    wgpu::BindGroupDescriptor desc{};
    desc.layout = program.GetBindGroupLayout(0);
    desc.label = label;
    desc.entryCount = entries.size();
    desc.entries = entries.data();
    const auto bindings = state.device.CreateBindGroup(&desc);
    wgpu::ComputePassDescriptor passDesc{};
    passDesc.label = label;
    auto pass = encoder.BeginComputePass(&passDesc);
    pass.SetPipeline(program);
    pass.SetBindGroup(0, bindings);
    const auto count = uvec3{(dims + group - size3_t{1}) / group};
    pass.DispatchWorkgroups(count.x, count.y, count.z);
    pass.End();
    ++state.stats.dispatches;
}

void checkInput(const Allocation& data, const Allocation& output) {
    if (&data == &output) throw Exception("WebGPU volume input and output cannot alias");
    if (data.state != output.state) throw Exception("WebGPU volume devices differ");
    if (data.physical.sampleType != "f32") {
        throw Exception("This WebGPU kernel accepts Float32 or UInt8 volumes");
    }
}

std::string inputDeclaration(const VolumeWebGPU& volume, size_t index) {
    constexpr std::array<std::string_view, 6> channels{"v.x", "v.y", "v.z", "v.w", "0.0", "1.0"};
    auto mask = volume.getSwizzleMask();
    auto channel = [&](size_t i) {
        const auto c = static_cast<size_t>(mask[i]);
        if (c == 3 && volume.getDataFormat()->getComponents() == 3) return std::string_view{"1.0"};
        return channels.at(c);
    };
    return fmt::format(R"(
        @group(0) @binding({}) var input{}: texture_3d<f32>;
        fn load{}(p: vec3u) -> vec4f {{
            let v = textureLoad(input{}, p, 0);
            return vec4f({}, {}, {}, {});
        }}
    )",
                       index + 1, index, index, index, channel(0), channel(1), channel(2),
                       channel(3));
}

std::string outputDeclaration(const Allocation& output, size_t binding) {
    using F = wgpu::TextureFormat;
    const auto format = output.physical.format;
    if (format == F::R8Unorm || format == F::RG8Unorm) {
        // A single invocation owns one word, including the last partial word.
        // The layout is consumed by CopyBufferToTexture without CPU conversion.
        return fmt::format(R"(
            @group(0) @binding({}) var<storage, read_write> words: array<u32>;
            @compute @workgroup_size(4,4,4)
            fn main(@builtin(global_invocation_id) id: vec3u) {{
                let dims = textureDimensions(input0);
                let lanes = {}u;
                let x = id.x * lanes;
                if (x >= dims.x || id.y >= dims.y || id.z >= dims.z) {{ return; }}
                var v = vec4f(0.0);
                for (var i = 0u; i < lanes && x+i < dims.x; i++) {{
                    let sample = evaluate(vec3u(x+i, id.yz));
                    if (lanes == 4u) {{ v[i] = sample.x; }}
                    else {{ v[2u*i] = sample.x; v[2u*i+1u] = sample.y; }}
                }}
                let stride = ((dims.x * (4u/lanes) + 255u) / 256u) * 64u;
                words[(id.z*dims.y + id.y)*stride + id.x] = pack4x8unorm(v);
            }}
        )",
                           binding, 4 / output.physical.bytes);
    }
    const auto name = [format]() -> std::string_view {
        switch (format) {
            case F::R32Float:    return "r32float";
            case F::RG32Float:   return "rg32float";
            case F::RGBA32Float: return "rgba32float";
            case F::RGBA8Unorm:  return "rgba8unorm";
            default:             throw Exception("Unsupported WebGPU volume output format");
        }
    }();
    return fmt::format(R"(
        @group(0) @binding({}) var dst: texture_storage_3d<{}, write>;
        @compute @workgroup_size(4,4,4)
        fn main(@builtin(global_invocation_id) p: vec3u) {{
            if (any(p >= textureDimensions(dst))) {{ return; }}
            textureStore(dst, p, evaluate(p));
        }}
    )",
                       binding, name);
}

}  // namespace

void dispatchVolume(std::string_view label, std::string_view wgsl,
                    std::span<const std::byte> parameters, const VolumeWebGPU& input,
                    VolumeWebGPU& output, const VolumeWebGPU* second) {
    const auto& src = input.resource();
    auto& dst = output.resource();
    checkInput(src, dst);
    if (second) checkInput(second->resource(), dst);
    if (src.extent != dst.extent) throw Exception("WebGPU volume extent mismatch");
    if (parameters.empty() || parameters.size() % 16 != 0) {
        throw Exception("WebGPU volume parameters must occupy whole 16-byte blocks");
    }
    auto& state = *dst.state;
    auto lock = state.acquire();
    const bool packed = !dst.physical.storage;
    const auto pitch = ((dst.extent.x * dst.physical.bytes + 255) / 256) * 256;
    const auto size = pitch * dst.extent.y * dst.extent.z;
    if (packed && size > state.info.maxStorageBufferBindingSize) {
        throw Exception(SourceContext{}, "WebGPU packed volume needs {} bytes, binding limit {}",
                        size, state.info.maxStorageBufferBindingSize);
    }

    const size_t last = second ? 3 : 2;
    std::string code{wgsl};
    code += "\n@group(0) @binding(0) var<uniform> params: Parameters;\n";
    code += inputDeclaration(input, 0);
    if (second) code += inputDeclaration(*second, 1);
    code += outputDeclaration(dst, last);
    auto program = computePipeline(state, label, code);

    state.device.PushErrorScope(wgpu::ErrorFilter::Validation);
    using U = wgpu::BufferUsage;
    auto uniform = makeBuffer(state, label, U::Uniform | U::CopyDst, parameters.size());
    state.queue.WriteBuffer(uniform, 0, parameters.data(), parameters.size());
    std::array<wgpu::BindGroupEntry, 4> entries{};
    for (uint32_t i = 0; i <= last; ++i) entries[i].binding = i;
    entries[0].buffer = uniform;
    entries[0].size = parameters.size();
    entries[1].textureView = src.texture.CreateView();
    if (second) entries[2].textureView = second->resource().texture.CreateView();
    auto dims = dst.extent;
    if (packed) {
        entries[last].buffer = makeBuffer(state, label, U::Storage | U::CopySrc, size);
        entries[last].size = size;
        const auto lanes = 4 / dst.physical.bytes;
        dims.x = (dims.x + lanes - 1) / lanes;
    } else {
        entries[last].textureView = dst.texture.CreateView();
    }

    auto encoder = state.device.CreateCommandEncoder();
    encode(state, encoder, label, program, std::span{entries}.first(last + 1), dims);
    if (packed) {
        wgpu::TexelCopyBufferInfo from{};
        from.buffer = entries[last].buffer;
        from.layout.bytesPerRow = static_cast<uint32_t>(pitch);
        from.layout.rowsPerImage = static_cast<uint32_t>(dims.y);
        wgpu::TexelCopyTextureInfo to{};
        to.texture = dst.texture;
        const wgpu::Extent3D extent{static_cast<uint32_t>(dst.extent.x),
                                    static_cast<uint32_t>(dims.y), static_cast<uint32_t>(dims.z)};
        encoder.CopyBufferToTexture(&from, &to, &extent);
    }
    state.submit(encoder, label);
}

namespace {

// Use the CPU histogram's bin boundaries. Each channel ends with two extra counters
// for samples below and above the range. The editor uses the bin count statistics.
std::shared_ptr<std::vector<Histogram1D>> displayHistograms(const uint32_t* data, size_t bins,
                                                            size_t channels,
                                                            const DataMapper& axis) {
    auto result = std::make_shared<std::vector<Histogram1D>>(channels);
    for (size_t c = 0; c < channels; ++c) {
        const auto* begin = data + c * (bins + 2);
        auto& h = (*result)[c];
        h.counts.assign(begin, begin + bins);
        h.totalCounts = std::accumulate(begin, begin + bins + 2, size_t{0});
        h.maxCount = *std::ranges::max_element(h.counts);
        h.dataMap = axis;
        h.underflow = begin[bins];
        h.overflow = begin[bins + 1];
        h.histStats = util::calculateHistogramStats(h.counts);
        h.name = fmt::format("Channel: {}", c);
    }
    return result;
}

struct VolumeTFData final : TFData::Implementation<VolumeInport> {
    using Implementation::Implementation;

    std::unique_ptr<Base> clone() const override { return std::make_unique<VolumeTFData>(port); }

    HistogramCache::Result calculateHistograms(
        const std::function<HistogramCache::Callback>& whenDone) const override;
};

HistogramCache::Result VolumeTFData::calculateHistograms(
    const std::function<HistogramCache::Callback>& whenDone) const {
    const auto volume = port->getData();
    if (!volume || !volume->hasRepresentation<VolumeWebGPU>()) {
        return Implementation::calculateHistograms(whenDone);
    }

    const auto& src = volume->getRepresentation<VolumeWebGPU>()->resource();
    const auto& map = volume->dataMap;
    if (src.physical.sampleType != "f32" || !(map.dataRange.y > map.dataRange.x)) return {};
    const bool normalized = src.format->getNumericType() == NumericType::UnsignedInteger;
    const auto [bins, range] = normalized ? util::detail::optimalBinCount<uint8_t>(map, 2048)
                                          : util::detail::optimalBinCount<float>(map, 2048);
    if (bins < 2 || !std::isfinite(range)) return {};
    const auto channels = src.format->getComponents();
    const auto bytes = channels * (bins + 2) * sizeof(uint32_t);
    const auto label = "Inviwo volume histogram";
    const std::string code = R"(
        struct Parameters { low: f32, scale: f32, bins: u32, normalizedBytes: u32 }
        @group(0) @binding(0) var field: texture_3d<f32>;
        @group(0) @binding(1) var<uniform> params: Parameters;
        @group(0) @binding(2) var<storage, read_write> counts: array<atomic<u32>>;

        @compute @workgroup_size(4,4,4)
        fn main(@builtin(global_invocation_id) p: vec3u) {
            if (any(p >= textureDimensions(field))) { return; }
            var value = textureLoad(field, p, 0);
            if (params.normalizedBytes != 0u) { value = round(value * 255.0); }
            let stride = params.bins + 2u;
            let channels = arrayLength(&counts) / stride;
            for (var c = 0u; c < channels; c++) {
                if ((bitcast<u32>(value[c]) & 0x7f800000u) == 0x7f800000u) { continue; }
                let x = (value[c] - params.low) * params.scale;
                var bin = params.bins;
                if (x >= f32(params.bins)) { bin += 1u; }
                else if (x >= 0.0) { bin = u32(x); }
                atomicAdd(&counts[c * stride + bin], 1u);
            }
        }
    )";

    auto& state = *src.state;
    auto lock = state.acquire();
    const auto program = computePipeline(state, label, code);
    state.device.PushErrorScope(wgpu::ErrorFilter::Validation);
    using U = wgpu::BufferUsage;
    struct Params {
        float low, scale;
        uint32_t bins, normalizedBytes;
    };
    const Params params{static_cast<float>(map.dataRange.x), static_cast<float>((bins - 1) / range),
                        static_cast<uint32_t>(bins), normalized ? 1u : 0u};
    auto uniform = makeBuffer(state, label, U::Uniform | U::CopyDst, sizeof(params));
    state.queue.WriteBuffer(uniform, 0, &params, sizeof(params));
    auto counts = makeBuffer(state, label, U::Storage | U::CopySrc, bytes);
    auto staging = makeBuffer(state, label, U::MapRead | U::CopyDst, bytes);
    std::array<wgpu::BindGroupEntry, 3> entries{};
    entries[0].binding = 0;
    entries[0].textureView = src.texture.CreateView();
    entries[1].binding = 1;
    entries[1].buffer = uniform;
    entries[1].size = sizeof(params);
    entries[2].binding = 2;
    entries[2].buffer = counts;
    entries[2].size = bytes;
    auto encoder = state.device.CreateCommandEncoder();
    encode(state, encoder, label, program, entries, src.extent);
    encoder.CopyBufferToBuffer(counts, 0, staging, 0, bytes);
    state.submit(encoder, label);

    // Replacing a workspace or changing the input drops the editor's handle.
    // Never call a stale observer or touch Qt from a WebGPU callback.
    auto handle = std::make_shared<std::function<HistogramCache::Callback>>(whenDone);
    const dvec2 dataRange{map.dataRange.x, map.dataRange.x + range};
    const DataMapper axis{
        dataRange, {map.valueRange.x, map.mapFromDataToValue(dataRange.y)}, map.valueAxis};
    ++state.stats.mappings;
    staging.MapAsync(wgpu::MapMode::Read, 0, bytes, wgpu::CallbackMode::AllowSpontaneous,
                     [weak = std::weak_ptr{handle}, staging, bins, channels, bytes, axis](
                         wgpu::MapAsyncStatus status, wgpu::StringView) {
                         if (weak.expired()) return;
                         util::dispatchFrontAndForget([=]() {
                             const auto notify = weak.lock();
                             if (!notify) return;
                             if (status != wgpu::MapAsyncStatus::Success) return (*notify)(nullptr);
                             const auto* data = static_cast<const uint32_t*>(
                                 staging.GetConstMappedRange(0, bytes));
                             if (!data) return (*notify)(nullptr);
                             auto result = displayHistograms(data, bins, channels, axis);
                             staging.Unmap();
                             (*notify)(std::move(result));
                         });
                     });
    return {.handle = std::move(handle), .progress = HistogramCache::Progress::Calculating};
}

ChannelRanges reduceRanges(const Allocation& src) {
    if (src.physical.sampleType != "f32") {
        throw Exception("WebGPU range requires Float32 or UInt8 storage");
    }
    const bool layer = src.kind == Kind::Layer;
    const auto count = layer ? src.format->getComponents() : 1;
    const size3_t group = layer ? size3_t{8, 8, 1} : size3_t{4, 4, 4};
    // Both workgroup shapes have 64 invocations. Volume ranges combine all
    // logical components, while layer normalization needs one pair per channel.
    const std::string code =
        fmt::format(R"(
        const channels = {}u;
        const pairs = {}u;
        const normalizedBytes = {};
        alias Keys = array<u32,pairs>;
        struct Bounds {{ low: atomic<u32>, high: atomic<u32> }}
        @group(0) @binding(0) var field: texture_{}<f32>;
        @group(0) @binding(1) var<storage,read_write> bounds: array<Bounds,pairs>;
        var<workgroup> lows: array<Keys,64>;
        var<workgroup> highs: array<Keys,64>;
        @compute @workgroup_size({},{},{})
        fn main(@builtin(global_invocation_id) id: vec3u, @builtin(local_invocation_index) i: u32) {{
            let p = id.{};
        )",
                    src.format->getComponents(), count,
                    src.format->getNumericType() == NumericType::UnsignedInteger,
                    layer ? "2d" : "3d", group.x, group.y, group.z, layer ? "xy" : "xyz") +
        R"(
            var low: Keys;
            var high: Keys;
            for (var c = 0u; c < pairs; c++) { low[c] = 0xffffffffu; }
            if (all(p < textureDimensions(field))) {
                var value = textureLoad(field, p, 0);
                if (normalizedBytes) { value = round(value * 255.0); }
                for (var c = 0u; c < channels; c++) {
                    let bits = bitcast<u32>(value[c]);
                    if ((bits & 0x7f800000u) == 0x7f800000u) { continue; }
                    // Ordered IEEE-754 keys allow unsigned atomics for both signs.
                    let key = select(bits ^ 0x80000000u, ~bits, (bits & 0x80000000u) != 0u);
                    let k = min(c, pairs - 1u);
                    low[k] = min(low[k], key);
                    high[k] = max(high[k], key);
                }
            }
            lows[i] = low;
            highs[i] = high;
            for (var n = 32u; n > 0u; n /= 2u) {
                workgroupBarrier();
                if (i < n) {
                    for (var c = 0u; c < pairs; c++) {
                        lows[i][c] = min(lows[i][c], lows[i+n][c]);
                        highs[i][c] = max(highs[i][c], highs[i+n][c]);
                    }
                }
            }
            if (i == 0u) {
                for (var c = 0u; c < pairs; c++) {
                    atomicMin(&bounds[c].low, lows[0][c]);
                    atomicMax(&bounds[c].high, highs[0][c]);
                }
            }
        }
    )";
    const auto label = layer ? "Inviwo layer ranges" : "Inviwo volume range";
    auto& state = *src.state;
    auto lock = state.acquire();
    auto program = computePipeline(state, label, code);
    state.device.PushErrorScope(wgpu::ErrorFilter::Validation);
    using U = wgpu::BufferUsage;
    std::array<std::array<uint32_t, 2>, 4> keys;
    keys.fill({0xffffffffu, 0u});
    const auto bytes = count * sizeof(keys[0]);
    auto bounds = makeBuffer(state, label, U::Storage | U::CopyDst | U::CopySrc, bytes);
    auto staging = makeBuffer(state, label, U::MapRead | U::CopyDst, bytes);
    state.queue.WriteBuffer(bounds, 0, keys.data(), bytes);
    std::array<wgpu::BindGroupEntry, 2> entries{};
    entries[0].binding = 0;
    entries[0].textureView = src.texture.CreateView();
    entries[1].binding = 1;
    entries[1].buffer = bounds;
    entries[1].size = bytes;
    auto encoder = state.device.CreateCommandEncoder();
    encode(state, encoder, label, program, entries, src.extent, group);
    encoder.CopyBufferToBuffer(bounds, 0, staging, 0, bytes);
    state.submit(encoder, label);
    std::memcpy(keys.data(), state.map(staging, bytes), bytes);
    staging.Unmap();
    ++state.stats.rangeReadbacks;
    state.stats.rangeBytes += bytes;
    const auto decode = [](uint32_t key) {
        return std::bit_cast<float>(key & 0x80000000u ? key ^ 0x80000000u : ~key);
    };
    ChannelRanges result{};
    for (size_t i = 0; i < count; ++i) {
        const auto [low, high] = keys[i];
        if (low <= high) result[i] = dvec2{decode(low), decode(high)};
    }
    return result;
}

}  // namespace

std::optional<dvec2> volumeRange(const VolumeWebGPU& input) {
    return reduceRanges(input.resource())[0];
}

TFData volumeTFData(VolumeInport& port) { return TFData{std::make_unique<VolumeTFData>(&port)}; }

ChannelRanges layerRanges(const LayerWebGPU& input) {
    if (input.getLayerType() != LayerType::Color) throw Exception("Expected a color layer");
    return reduceRanges(input.resource());
}

}  // namespace inviwo::webgpu
