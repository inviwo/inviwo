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

#include <modules/basegl/baseglmoduledefine.h>

#include <inviwo/core/datastructures/light/lightsource.h>
#include <inviwo/core/ports/datainport.h>
#include <inviwo/core/ports/volumeport.h>
#include <inviwo/core/processors/processor.h>
#include <inviwo/core/processors/processorinfo.h>
#include <inviwo/core/properties/boolcompositeproperty.h>
#include <inviwo/core/properties/boolproperty.h>
#include <inviwo/core/properties/cameraproperty.h>
#include <inviwo/core/properties/optionproperty.h>
#include <inviwo/core/properties/ordinalproperty.h>
#include <inviwo/core/properties/transferfunctionproperty.h>
#include <inviwo/core/util/formats.h>
#include <inviwo/core/util/glmvec.h>
#include <inviwo/core/util/glmmat.h>
#include <modules/opengl/buffer/framebufferobject.h>
#include <modules/opengl/shader/shader.h>
#include <modules/opengl/texture/texture3d.h>

#include <array>
#include <memory>

namespace inviwo {

class Volume;

/**
 * @brief Computes a light volume with scattering and shadowing using slice-based propagation.
 *
 * Implementation of Ropinski, Döring, Rezk-Salama: "Interactive Volumetric Lighting Simulating
 * Scattering and Shadowing", IEEE Pacific Visualization 2010. The light volume stores the
 * chromaticity of the in-scattered light (RGB) and the attenuated luminance (A). The chromaticity
 * is blurred within a cone using a Phong lobe phase function while the luminance is propagated
 * with a single fetch to retain hard shadow borders. An optional second pass propagates the light
 * towards the camera to simulate scattering towards the eye.
 */
class IVW_MODULE_BASEGL_API LightScatteringVolumeGL : public Processor {
public:
    enum class OutputMode { Illumination, Chromaticity, Luminance };

    LightScatteringVolumeGL();
    virtual ~LightScatteringVolumeGL() = default;

    virtual const ProcessorInfo& getProcessorInfo() const override;
    static const ProcessorInfo processorInfo_;

    virtual void initializeResources() override;

protected:
    virtual void process() override;

private:
    /// Light or camera, given in texture coordinates of the input volume
    struct Source {
        bool point{true};
        /// position of a point source
        vec3 position{0.0f};
        /// direction in which the light travels through the volume (away from the light, or
        /// towards the camera) for a directional source
        vec3 direction{0.0f, 0.0f, 1.0f};
        vec4 color{1.0f};
    };

    /// State of one axis-aligned propagation pass
    struct Pass {
        Pass();

        FrameBufferObject fbo;
        Texture3D tex;
        /// dimensions of the permuted light volume
        size3_t dims{1};
        /// transforms permuted texture coordinates into volume texture coordinates
        mat4 permutation{1.0f};
        mat4 inversePermutation{1.0f};
        /// source in permuted texture coordinates
        vec3 sourcePosition{0.0f};
        vec3 direction{0.0f, 0.0f, 1.0f};
    };

    struct Propagation {
        std::array<Pass, 2> passes;
        /// weight of the primary pass, 1 means the secondary pass is not needed
        float blendingFactor{1.0f};
    };

    static Texture3D createTexture(size3_t dims, DataFormatId format, const vec4& borderColor);

    Source lightSource() const;
    Source viewSource() const;

    /// Selects the propagation axes based on the direction of travel through the volume center
    /// and updates the permutations, dimensions, and source positions of the passes.
    void setupPropagation(Propagation& prop, const Source& source, bool towardsSource);
    void propagate(Shader& shader, Propagation& prop, const Source& source);
    void blend(const Propagation& prop, Texture3D& target, OutputMode mode, float viewStrength);
    void blend(const Texture3D& primary, const mat4& primaryInv, const Texture3D& secondary,
               const mat4& secondaryInv, float blendingFactor, Texture3D& target, OutputMode mode,
               float viewStrength);
    void updateDefines(Shader& shader, bool pointSource) const;

    void updateVolume();
    void releaseViewPasses();

    size3_t outputDimensions() const;
    DataFormatId lightVolumeFormat() const;
    int kernelRadius() const;

    VolumeInport inport_;
    VolumeOutport outport_;
    DataInport<LightSource> lightSource_;

    TransferFunctionProperty transferFunction_;
    FloatProperty coneAngle_;
    FloatProperty phaseExponent_;
    BoolProperty blendAxes_;
    BoolCompositeProperty viewScattering_;
    CameraProperty camera_;
    FloatProperty viewStrength_;
    OptionProperty<OutputMode> outputMode_;
    OptionPropertyInt volumeSize_;
    BoolProperty floatPrecision_;

    Shader lightShader_;
    Shader viewShader_;
    Shader blendShader_;

    Propagation lightProp_;
    Propagation viewProp_;
    /// Result of the light pass in volume texture coordinates (rgb = chromaticity, a = luminance)
    Texture3D incidentTex_;
    FrameBufferObject blendFBO_;
    std::shared_ptr<Volume> volume_;

    size3_t dims_{0};
    bool volumeInvalid_{true};
    bool lightInvalid_{true};
    bool viewPassesAllocated_{false};
};

}  // namespace inviwo
