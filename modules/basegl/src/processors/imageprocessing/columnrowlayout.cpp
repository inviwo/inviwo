/*********************************************************************************
 *
 * Inviwo - Interactive Visualization Workshop
 *
 * Copyright (c) 2021-2026 Inviwo Foundation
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

#include <modules/basegl/processors/imageprocessing/columnrowlayout.h>

#include <inviwo/core/datastructures/image/imagetypes.h>
#include <inviwo/core/util/rendercontext.h>
#include <modules/opengl/inviwoopengl.h>
#include <modules/opengl/sharedopenglresources.h>
#include <modules/opengl/texture/textureunit.h>
#include <modules/opengl/texture/textureutils.h>

#include <glm/gtx/transform.hpp>
#include <ranges>

namespace inviwo {
namespace {

double aspect(const auto& dims) {
    return static_cast<double>(dims.x) / static_cast<double>(dims.y);
}
glm::dmat4 scale(const auto& srcDims, const auto& dstDims) {
    const auto sourceAspect = aspect(srcDims);
    const auto targetAspect = aspect(dstDims);
    return targetAspect < sourceAspect
               ? glm::scale(glm::dvec3(1.0, targetAspect / sourceAspect, 1.0))
               : glm::scale(glm::dvec3(sourceAspect / targetAspect, 1.0, 1.0));
}

}  // namespace

Layout::Layout(layout::Arrangement arrangement)
    : ColumnRowLayoutBase{arrangement, layout::Rounding::Extents, OutportDeterminesSize::No}
    , horizontalRenderer_(this)
    , verticalRenderer_(this)
    , labels_{"labels", "Labels", false}
    , format_{"format", "Format",
              "Format string, arguments `id`, `name`, and `index` are supported,"
              " default: `{id}`"_help,
              "{id}"}
    , font_{"font", "Font Settings"}
    , color_{"color", "Color", util::ordinalColor(vec4(0.5f, 0.5f, 0.5f, 1.0f))}
    , position_{"position", "Position", vec2(0.0f, 0.0f)}
    , offset_{"offset", "Offset", ivec2(0, 0)}

    , shader_("standard.vert", "img_copy.frag")
    , splits_{}
    , textRenderer_{[]() {
        // ensure the default context is active when creating the TextRenderer
        rendercontext::activateLocal();
        return TextRenderer{};
    }()}
    , textLabels_{}
    , textObjects_{}
    , textureRenderer_{} {

    font_.removeProperty(font_.anchorPos_);
    font_.removeProperty(font_.fontFace_);
    font_.removeProperty(font_.fontSize_);
    labels_.addProperties(format_, position_, offset_, font_.anchorPos_, font_.fontFace_,
                          font_.fontSize_, color_);
    labels_.setCollapsed(true);

    addProperty(labels_);

    horizontalRenderer_.setInvalidateAction(
        [this]() { invalidate(InvalidationLevel::InvalidOutput); });
    horizontalRenderer_.setDragAction(
        [this](float pos, int index) { horizontalSplitters_.set(index, pos); });

    verticalRenderer_.setInvalidateAction(
        [this]() { invalidate(InvalidationLevel::InvalidOutput); });
    verticalRenderer_.setDragAction(
        [this](float pos, int index) { verticalSplitters_.set(index, pos); });
}

void Layout::process() {
    const auto& inputs = images();
    utilgl::activateAndClearTarget(outport_, ImageType::ColorDepthPicking);

    shader_.activate();
    const TextureUnit colorUnit;
    const TextureUnit depthUnit;
    const TextureUnit pickingUnit;
    shader_.setUniform("color_", colorUnit.getUnitNumber());
    shader_.setUniform("depth_", depthUnit.getUnitNumber());
    shader_.setUniform("picking_", pickingUnit.getUnitNumber());

    for (auto&& [image, view] : std::views::zip(inputs, views())) {
        if (!view.empty() && image) {
            glViewport(view.pos.x, view.pos.y, view.size.x, view.size.y);
            shader_.setUniform("dataToClip", scale(image->getDimensions(), view.size));
            utilgl::bindTextures(*image, colorUnit, depthUnit, pickingUnit);
            utilgl::singleDrawImagePlaneRect();
        }
    }
    shader_.deactivate();

    auto* noise = SharedOpenGLResources::getPtr()->getNoiseShader();
    noise->activate();
    for (auto&& [image, view] : std::views::zip(inputs, views())) {
        if (!view.empty() && !image) {
            glViewport(view.pos.x, view.pos.y, view.size.x, view.size.y);
            utilgl::singleDrawImagePlaneRect();
        }
    }
    noise->deactivate();

    const ivec2 dim = outport_.getData()->getDimensions();
    glViewport(0, 0, dim.x, dim.y);

    if (splitterSettings_.enabled()) {
        auto toFloat = [](auto val) { return static_cast<float>(val); };

        auto hs = horizontalSplitters_.splits() | std::views::transform(toFloat);
        splits_.assign(hs.begin(), hs.end());
        horizontalRenderer_.render(splitterSettings_, splitter::Direction::Horizontal, splits_,
                                   outport_.getDimensions());

        auto vs = verticalSplitters_.splits() | std::views::transform(toFloat);
        splits_.assign(vs.begin(), vs.end());
        verticalRenderer_.render(splitterSettings_, splitter::Direction::Vertical, splits_,
                                 outport_.getDimensions());
    }

    if (labels_.isChecked()) {
        if (font_.fontFace_.isModified()) {
            textRenderer_.setFont(font_.fontFace_.get());
        }

        // check whether a property was modified
        if (input_.updateLabels(textLabels_, format_.get()) || color_.isModified() ||
            font_.anchorPos_.isModified() || font_.fontFace_.isModified() ||
            font_.fontSize_.isModified()) {
            updateLabelTextures();
        }

        const utilgl::DepthFuncState depthFunc(GL_ALWAYS);
        const utilgl::BlendModeState blending(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
        for (auto&& [tex, view] : std::views::zip(textObjects_, views())) {
            if (view.empty()) continue;
            // use integer position for best results
            const vec2 size(tex.bbox.textExtent);
            const vec2 shift = 0.5f * size * (font_.anchorPos_.get() + vec2(1.0f, 1.0f));

            ivec2 pos(position_.get() * vec2(view.size));
            pos += offset_.get() - ivec2(shift);

            glViewport(view.pos.x, view.pos.y, view.size.x, view.size.y);
            textureRenderer_.render(tex.texture, pos + tex.bbox.glyphsOrigin, view.size);
        }
    }

    utilgl::deactivateCurrentTarget();
}

void Layout::updateLabelTextures() {
    textRenderer_.setFontSize(font_.fontSize_.get());
    textRenderer_.setLineSpacing(font_.lineSpacing_.get());
    textObjects_.resize(textLabels_.size());
    for (auto&& [text, tex] : std::views::zip(textLabels_, textObjects_)) {
        tex = util::createTextTextureObject(textRenderer_, text, color_.get(), tex.texture);
    }
}

// The Class Identifier has to be globally unique. Use a reverse DNS naming scheme
const ProcessorInfo ColumnLayout::processorInfo_{
    "org.inviwo.ColumnLayout",  // Class identifier
    "Column Layout",            // Display name
    "Image Operation",          // Category
    CodeState::Stable,          // Code state
    Tags::GL | Tag("Layout"),   // Tags
    "Vertical layout which puts multiple input images on top of each other. "
    "Interactions are forwarded to the respective areas."_help,
};
const ProcessorInfo& ColumnLayout::getProcessorInfo() const { return processorInfo_; }
ColumnLayout::ColumnLayout() : Layout(layout::Arrangement::Column) {}

const ProcessorInfo RowLayout::processorInfo_{
    "org.inviwo.RowLayout",    // Class identifier
    "Row Layout",              // Display name
    "Image Operation",         // Category
    CodeState::Stable,         // Code state
    Tags::GL | Tag("Layout"),  // Tags
    "Horizontal layout which puts multiple input images next to each other. "
    "Interactions are forwarded to the respective areas"_help,
};
const ProcessorInfo& RowLayout::getProcessorInfo() const { return processorInfo_; }
RowLayout::RowLayout() : Layout(layout::Arrangement::Row) {}

const ProcessorInfo GridLayout::processorInfo_{
    "org.inviwo.GridLayout",   // Class identifier
    "Grid Layout",             // Display name
    "Image Operation",         // Category
    CodeState::Stable,         // Code state
    Tags::GL | Tag("Layout"),  // Tags
    "Grid layout which puts multiple input images into a grid. "
    "Interactions are forwarded to the respective areas"_help,
};
const ProcessorInfo& GridLayout::getProcessorInfo() const { return processorInfo_; }

GridLayout::GridLayout() : Layout(layout::Arrangement::Grid) {}

}  // namespace inviwo
