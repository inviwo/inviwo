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

#include <inviwo/webgpu/webgpumoduledefine.h>
#include <inviwo/core/datastructures/tfdata.h>
#include <inviwo/core/ports/volumeport.h>
#include <inviwo/core/util/glmvec.h>

#include <cstddef>
#include <optional>
#include <span>
#include <string_view>

namespace inviwo {

class VolumeWebGPU;

namespace webgpu {

/**
 * Run one invocation per logical output voxel. WGSL defines Parameters and
 * fn evaluate(pos: vec3u) -> vec4f. The generated interface supplies params,
 * input0, load0(pos) and optionally input1 and load1(pos). Loads apply swizzles.
 * Inputs use Float32 or UInt8, with UInt8 samples normalized to [0,1].
 * The output has the first input's extent and must be a distinct allocation.
 */
IVW_MODULE_WEBGPU_API void dispatchVolume(std::string_view label, std::string_view wgsl,
                                          std::span<const std::byte> parameters,
                                          const VolumeWebGPU& input, VolumeWebGPU& output,
                                          const VolumeWebGPU* second = nullptr);

/** Reduce finite texels across logical channels, transferring only the final pair. */
IVW_MODULE_WEBGPU_API std::optional<dvec2> volumeRange(const VolumeWebGPU& input);

/** Bind a volume port to a transfer function. GPU volumes return just the histogram
 * counts asynchronously, without materializing a VolumeRAM representation. */
IVW_MODULE_WEBGPU_API TFData volumeTFData(VolumeInport& port);

}  // namespace webgpu
}  // namespace inviwo
