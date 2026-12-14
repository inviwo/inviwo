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

#include <modules/basegl/processors/imageprocessing/imagesubsetgl.h>

#include <inviwo/core/datastructures/buffer/bufferram.h>
#include <inviwo/core/datastructures/image/image.h>
#include <modules/opengl/geometry/meshgl.h>
#include <modules/opengl/inviwoopengl.h>
#include <modules/opengl/openglutils.h>
#include <modules/opengl/texture/textureunit.h>
#include <modules/opengl/texture/textureutils.h>

namespace inviwo {

const ProcessorInfo ImageSubsetGL::processorInfo_{
    "org.inviwo.ImageSubsetGL",  // Class identifier
    "Image Subset",              // Display name
    "Image Operation",           // Category
    CodeState::Stable,           // Code state
    Tags::GL,                    // Tags
    R"(Extracts a region of an image. The region can be moved using mouse/touch interaction.
    Note that only the first color layer as well as the depth and picking layers are copied.
    )"_unindentHelp,
};
const ProcessorInfo& ImageSubsetGL::getProcessorInfo() const { return processorInfo_; }

ImageSubsetGL::ImageSubsetGL()
    : shader_("img_texturequad.vert", "img_copy.frag")
    , rect_(DrawType::Triangles, ConnectivityType::Strip,
            {{{-1.0f, -1.0f}, {0.f, 0.f}},
             {{1.0f, -1.0f}, {1.f, 0.f}},
             {{-1.0f, 1.0f}, {0.f, 1.f}},
             {{1.0f, 1.0f}, {1.f, 1.f}}},
            {0u, 1u, 2u, 3u}) {}

ImageSubsetGL::~ImageSubsetGL() = default;

void ImageSubsetGL::renderSubset(const Image& image, size2_t offset, size2_t dim) {
    const auto inputDim = image.getDimensions();
    const auto outImage = std::make_shared<Image>(dim, image.getDataFormat());
    // pass meta data on
    outImage->copyMetaDataFrom(image);

    outport_.setData(outImage);

    TextureUnit::setZeroUnit();

    TextureUnit colorUnit;
    TextureUnit depthUnit;
    TextureUnit pickingUnit;
    utilgl::activateAndClearTarget(outport_, ImageType::ColorDepthPicking);

    shader_.activate();
    shader_.setUniform("color_", colorUnit.getUnitNumber());
    shader_.setUniform("depth_", depthUnit.getUnitNumber());
    shader_.setUniform("picking_", pickingUnit.getUnitNumber());

    utilgl::bindTextures(image, colorUnit, depthUnit, pickingUnit);
    // Texture coordinates of the region we should copy
    const vec2 texOffset = vec2(offset) / vec2(inputDim);
    const vec2 texEnd = vec2(offset + dim) / vec2(inputDim);
    const auto texCoordsBuffer = rect_.getTypedBuffer<buffertraits::TexCoordBuffer<2>>();
    auto coords = texCoordsBuffer->getEditableRAMRepresentation();
    coords->set(0, texOffset);
    coords->set(1, {texEnd.x, texOffset.y});
    coords->set(2, {texOffset.x, texEnd.y});
    coords->set(3, texEnd);

    const utilgl::Enable<MeshGL> enable(rect_.getRepresentation<MeshGL>());
    const utilgl::DepthFuncState depth(GL_ALWAYS);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);

    shader_.deactivate();
    utilgl::deactivateCurrentTarget();
    TextureUnit::setZeroUnit();
}

}  // namespace inviwo
