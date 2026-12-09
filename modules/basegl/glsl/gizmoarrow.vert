/*********************************************************************************
 *
 * Inviwo - Interactive Visualization Workshop
 *
 * Copyright (c) 2016-2026 Inviwo Foundation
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

#include "utils/structs.glsl"

uniform GeometryParameters geometry;

// initialize camera matrices with the identity matrix to enable default rendering
// without any transformation, i.e. all lines in clip space
uniform CameraParameters camera = CameraParameters(mat4(1), mat4(1), mat4(1), mat4(1),
                                                   mat4(1), mat4(1), vec3(0), 0, 1);

uniform uint defaultPickID = 0;
uniform vec4 defaultColor = vec4(1, 1, 1, 1);
uniform float lineWidth = 2.0; // line width [pixel]

uniform vec3 start = vec3(0.05, 0.0, 0.0);
uniform vec3 stop = vec3(0.95, 0.0, 0.0);
uniform float widgetScaling = 1.0; // used to make the size of the arrow tip independent of the widget size

out LineVert {
    vec4 worldPosition;
    vec4 color;
    flat float radius;
    flat uint pickID;
    flat uint index;
} vertex;
 
void main() {
    vertex.color = defaultColor;
    vertex.pickID = defaultPickID;
    vertex.index = gl_VertexID;

    float defaultWidth = 2.0;
    float radius = lineWidth * 0.5;
    float headRatio = clamp(0.11 * radius / widgetScaling, 0.1, 0.5);

    vec3 pos = start;
    if (gl_VertexID == 3) {
        pos = stop;
        radius *= 0.1;
    } else if (gl_VertexID == 2) {
        pos = mix(start, stop, 1.0 - headRatio);
        radius *= 3.0;
    } else if (gl_VertexID == 1) {
        // use a tiny offset for a transition between the line and the arrow head, otherwise the
        // line geometry shader will add rounded corners at the line "ends"
        float offset = 0.01 / widgetScaling;
        pos = mix(start, stop, 1.0 - headRatio + offset);
    }
    vertex.radius = radius;
    vertex.worldPosition = geometry.dataToWorld * vec4(pos, 1.0);

    gl_Position = camera.worldToClip * vertex.worldPosition;
}
