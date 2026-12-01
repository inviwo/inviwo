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


// Blends the results of the two axis-aligned propagation passes and writes the light volume.

#include "utils/structs.glsl"

uniform sampler3D lightVolume;
uniform sampler3D lightVolumeSec;
// weight of the primary pass, if >= 1 the secondary pass is ignored
uniform float blendingFactor;

// incident light from the light pass, used to scale the effect of the view pass
uniform sampler3D incidentLight;
uniform float viewStrength = 1.0;

#define OUTPUT_ILLUMINATION 0
#define OUTPUT_CHROMATICITY 1
#define OUTPUT_LUMINANCE 2
uniform int outputMode = OUTPUT_CHROMATICITY;

in vec4 texCoord;
in vec4 permutedPosInv;
in vec4 permutedPosInvSec;

void main() {
    vec4 light = texture(lightVolume, permutedPosInv.xyz);
    if (blendingFactor < 1.0) {
        vec4 lightSec = texture(lightVolumeSec, permutedPosInvSec.xyz);
        light = mix(lightSec, light, blendingFactor);
    }

    if (viewStrength < 1.0) {
        light = mix(texture(incidentLight, texCoord.xyz), light, viewStrength);
    }

    switch (outputMode) {
        case OUTPUT_ILLUMINATION:
            FragData0 = vec4(light.rgb * light.a, light.a);
            break;
        case OUTPUT_LUMINANCE:
            FragData0 = vec4(light.aaa, light.a);
            break;
        case OUTPUT_CHROMATICITY:
        default:
            FragData0 = light;
            break;
    }
}
