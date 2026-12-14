/*********************************************************************************
 *
 * Inviwo - Interactive Visualization Workshop
 *
 * Copyright (c) 2014-2026 Inviwo Foundation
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

#include <modules/basegl/processors/imageprocessing/imagelayoutgl.h>

#include <inviwo/core/datastructures/image/imagetypes.h>
#include <inviwo/core/ports/imageport.h>
#include <inviwo/core/ports/outport.h>
#include <inviwo/core/processors/processorinfo.h>
#include <inviwo/core/processors/processorstate.h>
#include <inviwo/core/processors/processortags.h>
#include <inviwo/core/util/glmvec.h>
#include <modules/opengl/inviwoopengl.h>
#include <modules/opengl/shader/shader.h>
#include <modules/opengl/sharedopenglresources.h>
#include <modules/opengl/texture/textureunit.h>
#include <modules/opengl/texture/textureutils.h>

#include <algorithm>
#include <ranges>
#include <cstddef>
#include <memory>

#include <glm/common.hpp>
#include <glm/vec2.hpp>
#include <glm/vector_relational.hpp>
#include <glm/gtx/component_wise.hpp>

namespace inviwo {
class Inport;

const ProcessorInfo ImageLayoutGL::processorInfo_{
    "org.inviwo.ImageLayoutGL",  // Class identifier
    "Image Layout",              // Display name
    "Image Operation",           // Category
    CodeState::Experimental,     // Code state
    Tags::GL,                    // Tags
    R"(Provides layouting for multiple input images. The order of the input images will determine
    the result. A mouse click activates the respective area for handling mouse/key interactions.
    Available layouts include:

    * __Single__ The first input image fills the entire output.
    * __Horizontal Split__ Two images are put on top of each other.
    * __Vertical Split__ Two images are put next to each other side by side.
    * __Cross Split__ Two-by-two layout of up to four images filled from left to right and top
      to bottom.
    * __Three Left One Right__ The first 3 images are vertically arranged on the left, the fourth
      is shown on the right.
    * __Three Right One Left__ The first 3 images are vertically arranged on the right, the fourth
      is shown on the left.
    * __Horizontal Split Multiple__ Two or more images are put on top of each other.
    * __Vertical Split Multiple__ Two or more images are put next to each other side by side.


    Minimum left/right/top/bottom sizes will be respected until the output size is smaller than
    the minimum. Maximum left/right/top/bottom sizes will be respected until there is a conflict,
    for example max left and right set to 500 but output size is larger than 500+500, at which
    point left/bottom will have precedence.
    )"_unindentHelp};

const ProcessorInfo& ImageLayoutGL::getProcessorInfo() const { return processorInfo_; }

ImageLayoutGL::ImageLayoutGL() : shader_("img_texturequad.vert", "img_copy.frag") {
    shader_.onReload([this]() { invalidate(InvalidationLevel::InvalidResources); });
}

ImageLayoutGL::~ImageLayoutGL() = default;

void ImageLayoutGL::process() {
    TextureUnit::setZeroUnit();
    TextureUnit colorUnit;
    TextureUnit depthUnit;
    TextureUnit pickingUnit;
    utilgl::activateAndClearTarget(outport_, ImageType::ColorDepthPicking);

    shader_.activate();
    shader_.setUniform("color_", colorUnit.getUnitNumber());
    shader_.setUniform("depth_", depthUnit.getUnitNumber());
    shader_.setUniform("picking_", pickingUnit.getUnitNumber());

    auto images =
        multiInport_.getConnectedOutports() | std::views::transform([&](Outport* outport) {
            if (outport->isReady()) {
                // NOLINTNEXTLINE(cppcoreguidelines-pro-type-static-cast-downcast)
                return static_cast<ImageOutport*>(outport)->getDataForPort(&multiInport_);
            } else {
                return std::shared_ptr<const Image>{};
            }
        });

    for (auto&& [image, view] : std::views::zip(images, viewManager_.getViews())) {
        if (!view.empty() && image) {
            utilgl::bindTextures(*image, colorUnit, depthUnit, pickingUnit);
            glViewport(view.pos.x, view.pos.y, view.size.x, view.size.y);
            utilgl::singleDrawImagePlaneRect();
        }
    }

    auto* noise = SharedOpenGLResources::getPtr()->getNoiseShader();
    noise->activate();
    for (auto&& [image, view] : std::views::zip(images, viewManager_.getViews())) {
        if (!view.empty() && !image) {
            glViewport(view.pos.x, view.pos.y, view.size.x, view.size.y);
            utilgl::singleDrawImagePlaneRect();
        }
    }

    for (auto&& view : viewManager_.getViews() | std::views::drop(images.size())) {
        if (!view.empty()) {
            glViewport(view.pos.x, view.pos.y, view.size.x, view.size.y);
            utilgl::singleDrawImagePlaneRect();
        }
    }

    noise->deactivate();

    const ivec2 dim = outport_.getData()->getDimensions();
    glViewport(0, 0, dim.x, dim.y);

    shader_.deactivate();
    utilgl::deactivateCurrentTarget();
    TextureUnit::setZeroUnit();
}

}  // namespace inviwo
