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

#include <inviwo/basewebgpu/basewebgpumodule.h>
#include <inviwo/basewebgpu/processors/colorprocessors.h>
#include <inviwo/basewebgpu/processors/imagegeometry.h>
#include <inviwo/basewebgpu/processors/imageprocessors.h>
#include <inviwo/basewebgpu/processors/meshprocessors.h>
#include <inviwo/basewebgpu/processors/normalization.h>
#include <inviwo/basewebgpu/processors/stencilprocessors.h>
#include <inviwo/basewebgpu/processors/volumeprocessors.h>

namespace inviwo {

BaseWebGPUModule::BaseWebGPUModule(InviwoApplication* app) : InviwoModule(app, "BaseWebGPU") {
    registerProcessor<webgpu::VectorMagnitude>();
    registerProcessor<webgpu::VolumeBinary>();
    registerProcessor<webgpu::VolumeDiff>();
    registerProcessor<webgpu::RedGreenProcessor>();
    registerProcessor<webgpu::FirstIVWProcessor>();
    registerProcessor<webgpu::LayerInvert>();
    registerProcessor<webgpu::ImageInvert>();
    registerProcessor<webgpu::ImageGrayscale>();
    registerProcessor<webgpu::LayerGrayscale>();
    registerProcessor<webgpu::ImageGamma>();
    registerProcessor<webgpu::ImageBinary>();
    registerProcessor<webgpu::LayerBinary>();
    registerProcessor<webgpu::ImageColorMapping>();
    registerProcessor<webgpu::LayerColorMapping>();
    registerProcessor<webgpu::ImageChannelSelect>();
    registerProcessor<webgpu::ImageChannelCombine>();
    registerProcessor<webgpu::ImageLayer>();
    registerProcessor<webgpu::ImageCompositeProcessor>();
    registerProcessor<webgpu::ImageMixer>();
    registerProcessor<webgpu::ImageGradient>();
    registerProcessor<webgpu::LayerGradient>();
    registerProcessor<webgpu::Jacobian2D>();
    registerProcessor<webgpu::FindEdges>();
    registerProcessor<webgpu::ImageHighPass>();
    registerProcessor<webgpu::ImageLowPass>();
    registerProcessor<webgpu::LayerNormalization>();
    registerProcessor<webgpu::ImageNormalizationProcessor>();
    registerProcessor<webgpu::ImageResample>();
    registerProcessor<webgpu::ImageScaling>();
    registerProcessor<webgpu::ImageSubset>();
    registerProcessor<webgpu::ImageLayout>();
    registerProcessor<webgpu::RowLayout>();
    registerProcessor<webgpu::ColumnLayout>();
    registerProcessor<webgpu::GridLayout>();
    registerProcessor<webgpu::SplitImage>();
    registerProcessor<webgpu::ImageOverlay>();
    registerProcessor<webgpu::Background>();
    registerProcessor<webgpu::VolumeSlice>();
    registerProcessor<webgpu::AnalyticVolumeRaycaster>();
    registerProcessor<webgpu::Mesh2DRenderProcessor>();
    registerProcessor<webgpu::MeshRenderProcessor>();
    registerProcessor<webgpu::MeshPicking>();
    registerProcessor<webgpu::EntryExitPoints>();
    registerProcessor<webgpu::VolumeRaycaster>();
}

}  // namespace inviwo
