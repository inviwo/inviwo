/*********************************************************************************
 *
 * Inviwo - Interactive Visualization Workshop
 *
 * Copyright (c) 2013-2026 Inviwo Foundation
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

#include <modules/basegl/baseglmoduledefine.h>

#include <inviwo/core/datastructures/light/lightsource.h>
#include <inviwo/core/ports/datainport.h>
#include <inviwo/core/ports/volumeport.h>
#include <inviwo/core/processors/processor.h>
#include <inviwo/core/processors/processorinfo.h>
#include <inviwo/core/properties/boolproperty.h>
#include <inviwo/core/properties/optionproperty.h>
#include <inviwo/core/properties/transferfunctionproperty.h>
#include <inviwo/core/util/formats.h>
#include <inviwo/core/util/glmvec.h>
#include <inviwo/core/util/glmmat.h>
#include <modules/opengl/buffer/framebufferobject.h>
#include <modules/opengl/shader/shader.h>
#include <modules/opengl/texture/texture3d.h>

#include <array>
#include <memory>
#include <optional>

namespace inviwo {

class Volume;

/**
 * @brief Computes a light volume for a scalar volume using slice-based light propagation.
 *
 * Light is propagated slice by slice along the two volume axes that are closest to the light
 * direction and the two results are blended based on the angle between the light direction and
 * the closest axis. The transfer function is used to determine the absorption inside the volume.
 * Supports point and directional light sources.
 *
 * The propagation scheme and the axis blending follow Ropinski, Döring, Rezk-Salama: "Interactive
 * Volumetric Lighting Simulating Scattering and Shadowing", IEEE PacificVis 2010, but only the
 * shadowing (luminance) part is implemented. The scattering of the chromaticity within a cone and
 * the second pass towards the camera are not, hence the colored light volume only holds the light
 * color multiplied by the attenuation. See LightScatteringVolumeGL for a complete implementation.
 */
class IVW_MODULE_BASEGL_API LightVolumeGL : public Processor {
public:
    LightVolumeGL();
    virtual ~LightVolumeGL() = default;

    virtual const ProcessorInfo& getProcessorInfo() const override;
    static const ProcessorInfo processorInfo_;

protected:
    virtual void process() override;

private:
    /// State for one of the two axis-aligned propagation passes
    struct PropagationParameters {
        explicit PropagationParameters(const vec4& borderColor);

        FrameBufferObject fbo;
        Texture3D tex;
        mat4 axisPermutation{1.0f};
        mat4 axisPermutationINV{1.0f};
        mat4 axisPermutationLight{1.0f};
        vec4 permutedLightDirection{0.0f};
    };

    static Texture3D createLightTexture(size3_t dim, DataFormatId format, const vec4& borderColor);

    /// @return true if the light color changed
    bool lightSourceChanged();
    /// @return true if the internal textures were recreated and need to be reattached
    bool volumeChanged(bool lightColorChanged);

    void volumeSizeOptionChanged();
    void supportColoredLightChanged();

    void updatePermutationMatrices(const vec3& lightDir);

    size3_t outputDimensions(const size3_t& inputDimensions) const;
    DataFormatId lightVolumeFormat() const;
    const vec4& borderColor() const;

    VolumeInport inport_;
    VolumeOutport outport_;
    DataInport<LightSource> lightSource_;

    BoolProperty supportColoredLight_;
    OptionPropertyInt volumeSizeOption_;
    TransferFunctionProperty transferFunction_;
    BoolProperty floatPrecision_;

    Shader propagationShader_;
    Shader mergeShader_;

    static constexpr vec4 defaultBorderColor_{1.0f, 1.0f, 1.0f, 1.0f};
    vec4 lightColor_{1.0f};

    std::array<PropagationParameters, 2> propParams_;
    FrameBufferObject mergeFBO_;
    std::shared_ptr<Volume> volume_;

    float blendingFactor_{0.0f};
    bool internalVolumesInvalid_{false};
    size3_t volumeDimOut_{0};
    /// Light direction the permutation matrices were last computed for
    std::optional<vec3> lightDir_;
    vec3 lightPos_{0.0f};
    LightSourceType lightType_{LightSourceType::Directional};
};

}  // namespace inviwo
