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


// Slice-based light propagation with scattering and shadowing, after
// Ropinski, Döring, Rezk-Salama: "Interactive Volumetric Lighting Simulating Scattering and
// Shadowing", IEEE PacificVis 2010.
//
// Each fragment corresponds to one voxel of slice `sliceNum` in the permuted light volume, where
// the propagation runs along +z. The previously computed slice is read at the intersection with
// the ray through the source (light or camera).
//   chromaticity c(x) = (1 - a) * blur(c(prev)) + a * voxel.rgb   (Phong lobe within a cone)
//   luminance    l(x) = (1 - a) * l(prev)                          (single fetch, hard shadows)
// l is stored as transmittance (1 = fully lit) in the alpha channel.

#include "utils/structs.glsl"
#include "utils/sampler3d.glsl"
#include "utils/classification.glsl"
#include "utils/compositing.glsl"

uniform sampler3D volume;
uniform VolumeParameters volumeParameters;
uniform sampler2D transferFunc;

// slices computed so far, in permuted space. Only dimensions/reciprocalDimensions are set.
uniform sampler3D lightVolume;
uniform VolumeParameters lightVolumeParameters;

#ifdef VIEW_PASS
// incident light from the light pass, in (unpermuted) volume texture coordinates
uniform sampler3D incidentLight;
#endif

#ifdef POINT_SOURCE
// position of the light/camera in permuted texture coordinates
uniform vec3 sourcePosition;
#else
// propagation direction in permuted texture coordinates (unit length, z > 0)
uniform vec3 propagationDirection;
#endif

// maximum half angle of the scattering cone (radians), scaled down with increasing opacity
uniform float coneAngle;
// fall-off exponent beta of the Phong lobe phase function
uniform float phaseExponent;
uniform int sliceNum;

#ifndef KERNEL_RADIUS
#define KERNEL_RADIUS 1
#endif

in vec4 texCoord;          // permuted light volume coordinate
in vec4 permutedTexCoord;  // corresponding volume texture coordinate

// Direction in which light travels: away from the light, or towards the camera. Points from the
// previous slice to the current one, i.e. z > 0.
vec3 direction(in vec3 coord) {
#ifdef POINT_SOURCE
#ifdef VIEW_PASS
    return normalize(sourcePosition - coord);
#else
    return normalize(coord - sourcePosition);
#endif
#else
    return propagationDirection;
#endif
}

// Phong lobe blur of the chromaticity on the previous slice around `prevCoord`. `toPrev` is the
// vector from the current voxel to prevCoord, in voxel units. Weights are normalized to preserve
// energy.
vec3 scatteredChromaticity(in vec3 prevCoord, in vec3 toPrev, in float cosCone) {
    vec3 recipDims = lightVolumeParameters.reciprocalDimensions;
    vec3 axis = normalize(toPrev);

    // the center sample (alpha = 0, weight 1) is always included
    vec3 chroma = texture(lightVolume, prevCoord).rgb;
    float weightSum = 1.0;
    for (int dy = -KERNEL_RADIUS; dy <= KERNEL_RADIUS; ++dy) {
        for (int dx = -KERNEL_RADIUS; dx <= KERNEL_RADIUS; ++dx) {
            if (dx == 0 && dy == 0) continue;
            vec3 offset = vec3(dx, dy, 0.0);
            float cosAlpha = dot(axis, normalize(toPrev + offset));
            if (cosAlpha >= cosCone) {
                float weight = pow(max(cosAlpha, 0.0), phaseExponent);
                chroma += weight * texture(lightVolume, prevCoord + offset * recipDims).rgb;
                weightSum += weight;
            }
        }
    }
    return chroma / weightSum;
}

vec4 propagate(in vec3 coord, in vec3 volCoord) {
    vec4 voxel = getNormalizedVoxel(volume, volumeParameters, volCoord);
    vec4 color = applyTF(transferFunc, voxel);

    vec3 dir = direction(coord);
    float sliceDist = lightVolumeParameters.reciprocalDimensions.z;
    vec3 step = dir * (sliceDist / max(dir.z, 1e-4));
    vec3 prevCoord = coord - step;

    // opacity correction for the distance traveled between the slices
    color.a = 1.0 - pow(1.0 - color.a, length(step) * REF_SAMPLING_INTERVAL);

    float cosCone = cos(coneAngle * (1.0 - color.a));
    vec3 toPrev = -step * lightVolumeParameters.dimensions;

#ifdef VIEW_PASS
    vec4 incident = texture(incidentLight, volCoord);
    vec4 prev;
    vec3 chroma;
    if (sliceNum == 0) {
        // no slice behind the first one, start from the incident light
        prev = incident;
        chroma = incident.rgb;
    } else {
        prev = texture(lightVolume, prevCoord);
        chroma = scatteredChromaticity(prevCoord, toPrev, cosCone);
    }
    // Blend the outgoing chromaticity with the incident one and keep the brightest luminance,
    // light scattered towards the eye from behind brightens shadowed regions.
    return vec4((1.0 - color.a) * chroma + color.a * incident.rgb,
                max(incident.a, (1.0 - color.a) * prev.a));
#else
    // outside the volume the texture border provides the light color with full transmittance
    vec4 prev = texture(lightVolume, prevCoord);
    vec3 chroma = scatteredChromaticity(prevCoord, toPrev, cosCone);
    return vec4((1.0 - color.a) * chroma + color.a * color.rgb, (1.0 - color.a) * prev.a);
#endif
}

void main() {
    FragData0 = propagate(texCoord.xyz, permutedTexCoord.xyz);
}
