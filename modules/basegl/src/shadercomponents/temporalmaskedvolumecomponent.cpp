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

#include <modules/basegl/shadercomponents/temporalmaskedvolumecomponent.h>

#include <inviwo/core/algorithm/rangeutils.h>
#include <inviwo/core/datastructures/volume/volume.h>
#include <inviwo/core/util/stringconversion.h>
#include <inviwo/core/util/rendercontext.h>

#include <modules/basegl/shadercomponents/isocomponent.h>
#include <modules/basegl/shadercomponents/tfcomponent.h>
#include <modules/opengl/shader/shader.h>
#include <modules/opengl/shader/shaderobject.h>
#include <modules/opengl/texture/textureutils.h>
#include <modules/opengl/volume/volumeutils.h>
#include <modules/opengl/volume/volumegl.h>
#include <modules/opengl/openglutils.h>

#include <algorithm>

#include <fmt/format.h>

namespace inviwo {

TemporalMaskedVolumeComponent::TemporalMaskedVolumeComponent(std::string_view name,
                                                             Gradients gradients, Document help)
    : ShaderComponent()
    , volumePort{name, std::move(help)}
    , maskPort{fmt::format("{}Mask", name), "Masking volumes"_help}
    , gradients{gradients}
    , time{"time", "Time",
           util::ordinalCount(0.0, 1.0).set("The time to sample the temporal volume at"_help)}
    , interpolation{"interpolation",
                    "Interpolation",
                    "How to sample between adjacent frames"_help,
                    {{"nearest", "Nearest", Interpolation::Nearest},
                     {"linear", "Linear", Interpolation::Linear}},
                    1,
                    InvalidationLevel::InvalidResources}
    , prefetch{"prefetch", "Prefetch", "Schedule background loading of upcoming frames"_help, true}
    , prefetchAhead{"prefetchAhead", "Prefetch Ahead",
                    util::ordinalCount<size_t>(2u, 16u).set(
                        "Number of upcoming frames to prefetch"_help)}
    , masking{fmt::format("enable{}Mask", name), fmt::format("Enable masking for {}", name), false,
              InvalidationLevel::InvalidResources}
    , maskedValue{fmt::format("{}MaskedValue", name), "Masked Value",
                  util::ordinalSymmetricVector(1.0, 1.0).set(R"(
                        This value is used as reference value to determine whether a voxel is masked
                        or not when compared against the masking Volume.

                        ```
                        bool isMasked = sample(masking Volume) &lt;comp&gt; masked_value;
                        ```)"_unindentHelp)}
    , maskComparison{fmt::format("{}MaskComparison", name),
                     "Comparison Operator",
                     R"(Comparison operator used for comparing samples from the masking Volume and
                        the masked value. If the comparison returns true, the sampled voxel will be
                        suppressed, that is masked out.

                        ```
                        bool isMasked = sample(masking Volume) &lt;comp&gt; masked_value;
                        ```
                     )"_unindentHelp,
                     {{"equal", "==", "=="},
                      {"notEqual", "!=", "!="},
                      {"less", "<", "<"},
                      {"lessEqual", "<=", "<="},
                      {"greaterEqual", ">=", ">="},
                      {"greater", ">", ">"}},
                     0,
                     InvalidationLevel::InvalidResources} {

    maskPort.setOptional(true);
    masking.addProperties(maskedValue, maskComparison);
}

std::string_view TemporalMaskedVolumeComponent::getName() const {
    return volumePort.getIdentifier();
}

TFData TemporalMaskedVolumeComponent::tfData() { return TFData{&volumePort}; }

void TemporalMaskedVolumeComponent::initializeResources(Shader&) {}

void TemporalMaskedVolumeComponent::process(Shader& shader, TextureUnitContainer& cont) {
    const auto temporal = volumePort.getData();
    if (!temporal || temporal->empty()) return;

    const auto temporalMask = maskPort.getData();
    if (masking && (!temporalMask || temporalMask->empty())) return;

    const Seconds t{time.get()};

    if (interpolation.get() == Interpolation::Linear) {
        frame = temporal->interpolate(t);
    } else {
        frame.a = temporal->get(t);
        frame.b = frame.a;
        frame.t = 0.0;
    }
    if (!frame.a || !frame.b) return;

    if (masking) {
        maskFrame = temporalMask->interpolate(t);
    } else {
        maskFrame = {};
    }

    StrBuffer buff;
    utilgl::bindAndSetUniforms(shader, cont, *frame.a, getName());
    utilgl::bindAndSetUniforms(shader, cont, *frame.b, buff.replace("{}B", getName()));
    shader.setUniform(buff.replace("{}Blend", getName()), frame.t);

    if (masking) {
        utilgl::bindAndSetUniforms(shader, cont, *maskFrame.a,
                                   buff.replace("{}A", maskPort.getIdentifier()));
        utilgl::bindAndSetUniforms(shader, cont, *maskFrame.b,
                                   buff.replace("{}B", maskPort.getIdentifier()));
        shader.setUniform(buff.replace("{}edValue", maskPort.getIdentifier()), maskedValue);
    }

    if (prefetch.get()) {
        const auto forward = last.transform([&](Seconds l) { return t >= l; }).value_or(true);
        const auto current = temporal->nearestIndex(t);
        const auto count = prefetchAhead.get();
        const auto size = temporal->size();

        for (const auto i : views::iota_periodic(current, count, size, forward)) {
            temporal->prefetch(i, [](const std::shared_ptr<Volume>& vol) {
                rendercontext::activateLocal();
                vol->getRepresentation<VolumeGL>();
                // ensure that the texture upload has finished
                utilgl::fenceSync();
            });
            if (masking && temporalMask) {
                temporalMask->prefetch(i, [](const std::shared_ptr<Volume>& vol) {
                    rendercontext::activateLocal();
                    vol->getRepresentation<VolumeGL>();
                    // ensure that the texture upload has finished
                    utilgl::fenceSync();
                });
            }
        }
    }

    last = t;
}

std::vector<std::tuple<Inport*, std::string>> TemporalMaskedVolumeComponent::getInports() {
    return {{&volumePort, std::string{"volumes"}}, {&maskPort, std::string{"volumeMasks"}}};
}

std::vector<Property*> TemporalMaskedVolumeComponent::getProperties() {
    return {&time, &interpolation, &prefetch, &prefetchAhead, &masking};
}

namespace {

constexpr std::string_view uniforms = util::trim(R"(
uniform VolumeParameters {0}Parameters;
uniform sampler3D {0};
uniform VolumeParameters {0}BParameters;
uniform sampler3D {0}B;
uniform float {0}Blend = 0.0;
)");

constexpr std::string_view sampleFirst = util::trim(R"(
vec3 {0}SamplePosition = samplePosition;
)");

// Initialize the VoxelPrev value to the same as the first voxel value, this prevents
// isosurfaces being rendered at the volume boundaries.
constexpr std::string_view voxelFirst = util::trim(R"(
vec4 {0}Voxel = mix(getNormalizedVoxel({0}, {0}Parameters, {0}SamplePosition),
                    getNormalizedVoxel({0}B, {0}BParameters, {0}SamplePosition), {0}Blend);
vec4 {0}VoxelPrev = {0}Voxel;
)");

constexpr std::string_view sample = util::trim(R"(
{0}SamplePosition = samplePosition;
)");

constexpr std::string_view voxel = util::trim(R"(
{0}VoxelPrev = {0}Voxel;
{0}Voxel = mix(getNormalizedVoxel({0}, {0}Parameters, {0}SamplePosition),
               getNormalizedVoxel({0}B, {0}BParameters, {0}SamplePosition), {0}Blend);
)");

constexpr std::string_view gradientCalc = util::trim(R"(
normalize(mix(COMPUTE_GRADIENT_FOR_CHANNEL({0}Voxel, {0}, {0}Parameters, {0}SamplePosition, channel),
              COMPUTE_GRADIENT_FOR_CHANNEL({0}Voxel, {0}B, {0}BParameters, {0}SamplePosition, channel),
              {0}Blend))
)");

constexpr std::string_view gradientOrientation = util::trim(R"(
{0}Gradient *= sign({0}Voxel[channel] / {0}Parameters.texToNormalized.scale + {0}Parameters.texToNormalized.offset);
)");

constexpr std::string_view gradientFirst = util::trim(R"(
vec3 {0}GradientPrev = vec3(0);
vec3 {0}Gradient = vec3(0);
#if defined(GRADIENTS_ENABLED)
{0}Gradient = useSurfaceNormals ? -texture(surfaceNormal, texCoords).xyz :
                                  {calc};
if (!useSurfaceNormals) {{
    {orientation}
}}
#endif
)");

constexpr std::string_view gradient = util::trim(R"(
#if defined(GRADIENTS_ENABLED)
{0}GradientPrev = {0}Gradient;
{0}Gradient = {calc};
{orientation}
#endif
)");

constexpr std::string_view uniformsMasked = util::trim(R"(
uniform VolumeParameters {mask}AParameters;
uniform sampler3D {mask}A;
uniform VolumeParameters {mask}BParameters;
uniform sampler3D {mask}B;
uniform float {mask}edValue = 1.0;
)");

constexpr std::string_view voxelInitMasked = util::trim(R"(
bool {mask}edA = false;
bool {mask}edB = false;
vec4 {vol}Voxel = vec4(0);
)");

constexpr std::string_view voxelMasked = util::trim(R"(
{mask}edA = getNormalizedVoxel({mask}A, {mask}AParameters, {vol}SamplePosition).r {comp} {mask}edValue;
{mask}edB = getNormalizedVoxel({mask}B, {mask}BParameters, {vol}SamplePosition).r {comp} {mask}edValue;

if (!{mask}edA && !{mask}edB) {{
    {vol}Voxel = mix(getNormalizedVoxel({vol}, {vol}Parameters, {vol}SamplePosition),
                   getNormalizedVoxel({vol}B, {vol}BParameters, {vol}SamplePosition), {vol}Blend);
}} else if (!{mask}edA && {vol}Blend < 0.5) {{
    {vol}Voxel = getNormalizedVoxel({vol}, {vol}Parameters, {vol}SamplePosition);
}} else if (!{mask}edB && {vol}Blend >= 0.5) {{
    {vol}Voxel = getNormalizedVoxel({vol}B, {vol}BParameters, {vol}SamplePosition);
}}
)");

constexpr std::string_view gradientFirstMasked = util::trim(R"(
vec3 {vol}GradientPrev = vec3(0);
vec3 {vol}Gradient = vec3(0);
#if defined(GRADIENTS_ENABLED)

if (!{mask}edA && !{mask}edB) {{
    {vol}Gradient = {calc};
}} else if (!{mask}edA && {vol}Blend < 0.5) {{
    {vol}Gradient = COMPUTE_GRADIENT_FOR_CHANNEL({vol}Voxel, {vol}, {vol}Parameters, {vol}SamplePosition, channel);
}} else if (!{mask}edB && {vol}Blend >= 0.5) {{
    {vol}Gradient = COMPUTE_GRADIENT_FOR_CHANNEL({vol}Voxel, {vol}B, {vol}BParameters, {vol}SamplePosition, channel);
}}

if (useSurfaceNormals) {{
    {vol}Gradient = -texture(surfaceNormal, texCoords).xyz;
}} else {{
    {orientation}
}}
#endif
)");

constexpr std::string_view gradientMasked = util::trim(R"(
#if defined(GRADIENTS_ENABLED)
{vol}GradientPrev = {vol}Gradient;
if (!{mask}edA && !{mask}edB) {{
    {vol}Gradient = {calc};
}} else if (!{mask}edA && {vol}Blend < 0.5) {{
    {vol}Gradient = normalize(COMPUTE_GRADIENT_FOR_CHANNEL({vol}Voxel, {vol}, {vol}Parameters, {vol}SamplePosition, channel));
}} else if (!{mask}edB && {vol}Blend >= 0.5) {{
    {vol}Gradient = normalize(COMPUTE_GRADIENT_FOR_CHANNEL({vol}Voxel, {vol}B, {vol}BParameters, {vol}SamplePosition, channel));
}}
{orientation}
#endif
)");

constexpr std::string_view maskFade = util::trim(R"(
if ({mask}edA && {mask}edB) {{
    color.a = 0;
}} else if (!{mask}edA && {mask}edB && {vol}Blend < 0.5) {{
    color.a = mix(color.a, 0, clamp(2.0 * {vol}Blend, 0.0, 1.0));
}} else if (!{mask}edB && {mask}edA && {vol}Blend >= 0.5) {{
    color.a = mix(0, color.a, clamp(2.0 * ({vol}Blend - 0.5), 0.0, 1.0));
}}
)");

}  // namespace

auto TemporalMaskedVolumeComponent::getSegments() -> std::vector<Segment> {
    std::vector<Segment> segments{{.snippet = fmt::format(uniforms, getName()),
                                   .placeholder = placeholder::uniform,
                                   .priority = 400},
                                  {.snippet = fmt::format(sampleFirst, getName()),
                                   .placeholder = placeholder::first,
                                   .priority = 400}};

    if (!masking) {
        segments.emplace_back(fmt::format(voxelFirst, getName()), placeholder::first, 420);
        segments.emplace_back(fmt::format(sample, getName()), placeholder::loop, 400);
        segments.emplace_back(fmt::format(voxel, getName()), placeholder::loop, 420);
    } else {
        const std::string_view vol = getName();
        const std::string_view mask = maskPort.getIdentifier();

        segments.emplace_back(fmt::format(uniformsMasked, fmt::arg("mask", mask)),
                              placeholder::uniform, 400);
        segments.emplace_back(
            fmt::format(voxelInitMasked, fmt::arg("vol", vol), fmt::arg("mask", mask)),
            placeholder::first, 420);
        segments.emplace_back(fmt::format(voxelMasked, fmt::arg("vol", vol), fmt::arg("mask", mask),
                                          fmt::arg("comp", maskComparison.get())),
                              placeholder::first, 420);
        segments.emplace_back(fmt::format(maskFade, fmt::arg("vol", vol), fmt::arg("mask", mask)),
                              placeholder::first, 701);

        segments.emplace_back(fmt::format(sample, vol), placeholder::loop, 400);
        segments.emplace_back(fmt::format(voxelMasked, fmt::arg("vol", vol), fmt::arg("mask", mask),
                                          fmt::arg("comp", maskComparison.get())),
                              placeholder::loop, 420);
        segments.emplace_back(fmt::format(maskFade, fmt::arg("vol", vol), fmt::arg("mask", mask)),
                              placeholder::loop, 701);
    }

    if (gradients != Gradients::None) {
        const std::string calc = fmt::format(gradientCalc, getName());
        const std::string orientation = fmt::format(gradientOrientation, getName());

        segments.emplace_back(std::string{R"(#include "utils/gradients.glsl")"},
                              placeholder::include, 400);

        if (!masking) {
            segments.emplace_back(fmt::format(gradientFirst, getName(), fmt::arg("calc", calc),
                                              fmt::arg("orientation", orientation)),
                                  placeholder::first, 440);
            segments.emplace_back(fmt::format(gradient, getName(), fmt::arg("calc", calc),
                                              fmt::arg("orientation", orientation)),
                                  placeholder::loop, 440);
        } else {
            const std::string_view vol = getName();
            const std::string_view mask = maskPort.getIdentifier();

            segments.emplace_back(
                fmt::format(gradientFirstMasked, fmt::arg("vol", vol), fmt::arg("mask", mask),
                            fmt::arg("calc", calc), fmt::arg("orientation", orientation)),
                placeholder::first, 440);
            segments.emplace_back(
                fmt::format(gradientMasked, fmt::arg("vol", vol), fmt::arg("mask", mask),
                            fmt::arg("calc", calc), fmt::arg("orientation", orientation)),
                placeholder::loop, 440);
        }
    }

    return segments;
}

std::string TemporalMaskedVolumeComponent::getGradientString() const {
    return fmt::format("{0}Gradient", getName());
}

std::optional<size_t> TemporalMaskedVolumeComponent::channelsForVolume() const {
    if (const auto data = volumePort.getData(); data && !data->empty()) {
        if (const auto formatId = data->prototype().formatId) {
            return DataFormatBase::get(*formatId)->getComponents();
        }
    }
    return std::nullopt;
}

}  // namespace inviwo
