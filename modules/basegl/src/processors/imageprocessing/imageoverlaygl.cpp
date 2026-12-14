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

#include <modules/basegl/processors/imageprocessing/imageoverlaygl.h>

#include <modules/opengl/openglutils.h>
#include <modules/opengl/shader/shaderobject.h>
#include <modules/opengl/texture/textureunit.h>
#include <modules/opengl/texture/textureutils.h>

namespace inviwo {

const ProcessorInfo ImageOverlayGL::processorInfo_{
    "org.inviwo.ImageOverlayGL",  // Class identifier
    "Image Overlay",              // Display name
    "Image Operation",            // Category
    CodeState::Experimental,      // Code state
    Tags::GL,                     // Tags
    R"(Places one or more input images on top of the source image.
    ![](org.inviwo.ImageOverlayGL.png?classIdentifier=org.inviwo.ImageOverlayGL))"_unindentHelp,
};
const ProcessorInfo& ImageOverlayGL::getProcessorInfo() const { return processorInfo_; }

GLenum OverlayProperty::getBlendModeGL() const {
    return getBlendMode() == BlendMode::Replace ? GL_NONE : GL_SRC_ALPHA;
}

ImageOverlayGL::ImageOverlayGL()
    : ImageOverlayBase{std::make_unique<OverlayProperty>("overlay", "Overlay")}
    , shader_("img_identity.vert", "img_overlay.frag", Shader::Build::No) {
    shader_.onReload([this]() { invalidate(InvalidationLevel::InvalidResources); });
}

ImageOverlayGL::~ImageOverlayGL() = default;

void ImageOverlayGL::initializeResources() {
    if (overlayProperty_->getBlendMode() == OverlayProperty::BlendMode::Replace) {
        shader_.getFragmentShaderObject()->addShaderDefine("BLENDMODE_REPLACE");
    } else {
        shader_.getFragmentShaderObject()->removeShaderDefine("BLENDMODE_REPLACE");
    }

    shader_.build();
}

void ImageOverlayGL::process() {
    if (!enabled_.get()) {
        outport_.setData(inport_.getData());
        return;
    }

    utilgl::activateTargetAndCopySource(outport_, inport_, inviwo::ImageType::ColorDepthPicking);

    if (overlayPort_.isReady()) {  // draw overlay
        const utilgl::DepthFuncState depthFunc(GL_ALWAYS);

        ivec4 viewport = overlayProperty_->getViewport();
        int borderWidth = 0;
        if (border_.isChecked()) {
            // adjust viewport by border width
            borderWidth = borderWidth_.get();
            viewport += ivec4(-borderWidth, -borderWidth, 2 * borderWidth, 2 * borderWidth);
        }

        const utilgl::BlendModeState blendMode(
            static_cast<const OverlayProperty&>(*overlayProperty_).getBlendModeGL(),
            GL_ONE_MINUS_SRC_ALPHA);

        TextureUnit colorUnit;
        TextureUnit depthUnit;
        TextureUnit pickingUnit;
        shader_.activate();
        shader_.setUniform("color_", colorUnit.getUnitNumber());
        shader_.setUniform("depth_", depthUnit.getUnitNumber());
        shader_.setUniform("picking_", pickingUnit.getUnitNumber());
        shader_.setUniform("borderWidth_", borderWidth);
        shader_.setUniform("borderColor_", borderColor_.get());
        shader_.setUniform("viewport_", vec4(viewport));

        utilgl::bindTextures(overlayPort_, colorUnit, depthUnit, pickingUnit);

        const utilgl::ViewportState viewportState(viewport);
        utilgl::singleDrawImagePlaneRect();
        shader_.deactivate();
    }
    utilgl::deactivateCurrentTarget();
}

}  // namespace inviwo
