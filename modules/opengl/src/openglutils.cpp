/*********************************************************************************
 *
 * Inviwo - Interactive Visualization Workshop
 *
 * Copyright (c) 2012-2026 Inviwo Foundation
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

#include <modules/opengl/openglutils.h>

#include <inviwo/core/datastructures/image/imagetypes.h>
#include <inviwo/core/util/glmvec.h>
#include <inviwo/core/util/exception.h>
#include <inviwo/core/util/moveonlyvalue.h>
#include <inviwo/core/util/sourcecontext.h>
#include <inviwo/core/util/raiiutils.h>
#include <modules/opengl/openglexception.h>
#include <modules/opengl/texture/textureunit.h>

#include <algorithm>
#include <optional>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

#include <glm/gtc/type_ptr.hpp>
#include <glm/vec4.hpp>

namespace inviwo::utilgl {

std::array<GLint, 4> convertSwizzleMaskToGL(const SwizzleMask& mask) {
    const auto convertToGL = [](ImageChannel channel) -> GLint {
        switch (channel) {
            case ImageChannel::Red:   return static_cast<GLint>(GL_RED);
            case ImageChannel::Green: return static_cast<GLint>(GL_GREEN);
            case ImageChannel::Blue:  return static_cast<GLint>(GL_BLUE);
            case ImageChannel::Alpha: return static_cast<GLint>(GL_ALPHA);
            case ImageChannel::Zero:  return static_cast<GLint>(GL_ZERO);
            case ImageChannel::One:   return static_cast<GLint>(GL_ONE);
            default:                  return static_cast<GLint>(GL_ZERO);
        }
    };
    std::array<GLint, 4> swizzleMaskGL{};
    std::ranges::transform(mask, swizzleMaskGL.begin(), convertToGL);
    return swizzleMaskGL;
}

GLenum convertWrappingToGL(Wrapping wrap) {
    switch (wrap) {
        case Wrapping::Clamp:  return GL_CLAMP_TO_EDGE;
        case Wrapping::Repeat: return GL_REPEAT;
        case Wrapping::Mirror: return GL_MIRRORED_REPEAT;
        default:               return GL_CLAMP_TO_EDGE;
    }
}

Wrapping convertWrappingFromGL(GLenum wrap) {
    switch (wrap) {
        case GL_CLAMP_TO_EDGE:   return Wrapping::Clamp;
        case GL_REPEAT:          return Wrapping::Repeat;
        case GL_MIRRORED_REPEAT: return Wrapping::Mirror;
        default:                 throw OpenGLException("Unsupported Wrapping mode encountered");
    }
}

GLenum convertInterpolationToGL(InterpolationType interpolation) {
    switch (interpolation) {
        case InterpolationType::Linear:  return GL_LINEAR;
        case InterpolationType::Nearest: return GL_NEAREST;
        default:                         return GL_LINEAR;
    }
}

InterpolationType convertInterpolationFromGL(GLenum interpolation) {
    switch (interpolation) {
        case GL_LINEAR:  return InterpolationType::Linear;
        case GL_NEAREST: return InterpolationType::Nearest;
        default:
            throw OpenGLException(SourceContext{}, "Unsupported filtering mode encountered ({:x})",
                                  static_cast<unsigned int>(interpolation));
    }
}

SwizzleMask convertSwizzleMaskFromGL(const std::array<GLint, 4>& maskGL) {
    const auto convertFromGL = [](GLint channel) {
        switch (static_cast<GLenum>(channel)) {
            case GL_RED:   return ImageChannel::Red;
            case GL_GREEN: return ImageChannel::Green;
            case GL_BLUE:  return ImageChannel::Blue;
            case GL_ALPHA: return ImageChannel::Alpha;
            case GL_ZERO:  return ImageChannel::Zero;
            case GL_ONE:   return ImageChannel::One;
            default:       return ImageChannel::Zero;
        }
    };
    SwizzleMask mask;
    std::ranges::transform(maskGL, mask.begin(), convertFromGL);
    return mask;
}

void fenceSync() {
    auto* syncObj = glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
    if (!syncObj) {
        throw Exception{"OpenGL glFenceSync failed"};
    }
    const util::OnScopeExit onExit{[syncObj]() { glDeleteSync(syncObj); }};

    const GLuint64 timeoutInNanoSec = 50'000'000;  // 50ms

    auto res = glClientWaitSync(syncObj, GL_SYNC_FLUSH_COMMANDS_BIT, timeoutInNanoSec);
    while (res == GL_TIMEOUT_EXPIRED) {
        res = glClientWaitSync(syncObj, GL_SYNC_FLUSH_COMMANDS_BIT, timeoutInNanoSec);
    }
    switch (res) {
        case GL_WAIT_FAILED: throw Exception{"Error syncing with OpenGL 'GL_WAIT_FAILED'"}; break;
        case GL_ALREADY_SIGNALED:  // No queue to wait for
            [[fallthrough]];
        case GL_TIMEOUT_EXPIRED:  // Handled above
            [[fallthrough]];
        case GL_CONDITION_SATISFIED:  // Queue done.
            [[fallthrough]];
        default: break;
    }
}

PolygonModeState& PolygonModeState::operator=(PolygonModeState&& that) {
    if (this != &that) {
        mode_ = that.mode_;
        lineWidth_ = that.lineWidth_;
        pointSize_ = that.pointSize_;
        oldMode_ = that.oldMode_;
        oldLineWidth_ = that.oldLineWidth_;
        oldPointSize_ = that.oldPointSize_;

        that.mode_ = static_cast<GLint>(GL_NONE);
    }
    return *this;
}

PolygonModeState::PolygonModeState(PolygonModeState&& rhs)
    : mode_(rhs.mode_)
    , lineWidth_(rhs.lineWidth_)
    , pointSize_(rhs.pointSize_)
    , oldMode_(rhs.oldMode_)
    , oldLineWidth_(rhs.oldLineWidth_)
    , oldPointSize_(rhs.oldPointSize_) {
    rhs.mode_ = static_cast<GLint>(GL_NONE);
}

PolygonModeState::PolygonModeState(GLenum mode, GLfloat lineWidth, GLfloat pointSize)
    : mode_(static_cast<GLint>(mode))
    , lineWidth_(lineWidth)
    , pointSize_(pointSize)
    , oldMode_(0)
    , oldLineWidth_(0.0f)
    , oldPointSize_(0.0f) {
    // Only GL_FRONT_AND_BACK in core profile.
    glGetIntegerv(GL_POLYGON_MODE, &oldMode_);

    if (static_cast<GLint>(mode) != oldMode_) glPolygonMode(GL_FRONT_AND_BACK, mode);

    switch (static_cast<GLenum>(mode_)) {
        case GL_POINT: {
            glGetFloatv(GL_POINT_SIZE, &oldPointSize_);
            if (pointSize_ != oldPointSize_) {
                glPointSize(pointSize_);
            }
            break;
        }
        case GL_LINE: {
            glGetFloatv(GL_LINE_WIDTH, &oldLineWidth_);
            if (lineWidth_ != oldLineWidth_) {
                glLineWidth(lineWidth_);
            }
            break;
        }
        case GL_FILL:
        default:      break;
    }
}

PolygonModeState::~PolygonModeState() {
    if (mode_ != static_cast<GLint>(GL_NONE)) {
        switch (static_cast<GLenum>(mode_)) {
            case GL_POINT: {
                if (pointSize_ != oldPointSize_) {
                    glPointSize(oldPointSize_);
                }
                break;
            }
            case GL_LINE: {
                if (lineWidth_ != oldLineWidth_) {
                    glLineWidth(oldLineWidth_);
                }
                break;
            }
            case GL_FILL:
            default:      break;
        }
        if (mode_ != oldMode_) glPolygonMode(GL_FRONT_AND_BACK, static_cast<GLenum>(oldMode_));
    }
}

CullFaceState& CullFaceState::operator=(CullFaceState&& that) {
    if (this != &that) {
        GlBoolState::operator=(std::move(that));
        mode_ = that.mode_;
        oldMode_ = that.oldMode_;
        that.mode_ = that.oldMode_;
    }
    return *this;
}

CullFaceState::CullFaceState(CullFaceState&& rhs)
    : GlBoolState(std::move(rhs)), mode_(rhs.mode_), oldMode_(rhs.oldMode_) {
    rhs.mode_ = rhs.oldMode_;
}

CullFaceState::CullFaceState(GLenum mode)
    : GlBoolState(GL_CULL_FACE, mode != GL_NONE), mode_(static_cast<GLint>(mode)) {
    if (state_) {
        glGetIntegerv(GL_CULL_FACE_MODE, &oldMode_);
        if (oldMode_ != mode) {
            glCullFace(mode);
        }
    }
}

CullFaceState::~CullFaceState() {
    if (state_ && oldMode_ != mode_) {
        glCullFace(static_cast<GLenum>(oldMode_));
    }
}

GLint CullFaceState::getMode() const { return mode_; }

GlBoolState& GlBoolState::operator=(GlBoolState&& that) {
    if (this != &that) {
        target_ = GLenum{0};
        std::swap(target_, that.target_);
        state_ = that.oldState_;
        std::swap(state_, that.state_);
        oldState_ = that.oldState_;
    }
    return *this;
}

GlBoolState::GlBoolState(GlBoolState&& rhs)
    : target_(rhs.target_), oldState_(rhs.oldState_), state_(rhs.state_) {
    rhs.state_ = rhs.oldState_;
}

GlBoolState::GlBoolState(GLenum target, bool state) : target_(target), oldState_{}, state_(state) {
    oldState_ = (glIsEnabled(target_) == GL_TRUE);
    if (oldState_ != state_) {
        if (state) {
            glEnable(target_);
        } else {
            glDisable(target_);
        }
    }
}

GlBoolState::operator bool() const { return state_; }

GlBoolState::~GlBoolState() {
    if (oldState_ != state_) {
        if (oldState_) {
            glEnable(target_);
        } else {
            glDisable(target_);
        }
    }
}

TexParameter::TexParameter(const TextureUnit& unit, GLenum target, GLenum name, GLint value)
    : unit_(unit.getEnum()), target_(target), name_(name), oldValue_{} {
    glActiveTexture(unit_);
    glGetTexParameteriv(target_, name_, &oldValue_);
    glTexParameteri(target_, name_, value);
    TextureUnit::setZeroUnit();
}

TexParameter& TexParameter::operator=(TexParameter&& that) {
    if (this != &that) {
        unit_ = GLenum{0};
        std::swap(unit_, that.unit_);
        target_ = GLenum{0};
        std::swap(target_, that.target_);
        name_ = that.name_;
        oldValue_ = that.oldValue_;
    }
    return *this;
}

TexParameter::TexParameter(TexParameter&& rhs)
    : unit_(rhs.unit_), target_(rhs.target_), name_(rhs.name_), oldValue_(rhs.oldValue_) {
    rhs.target_ = GLenum{0};
}

TexParameter::~TexParameter() {
    if (unit_ != GLenum{0} && target_ != GLenum{0}) {
        glActiveTexture(unit_);
        glTexParameteri(target_, name_, oldValue_);
        TextureUnit::setZeroUnit();
    }
}

TexEnv& TexEnv::operator=(TexEnv&& that) {
    if (this != &that) {
        unit_ = GLenum{0};
        std::swap(unit_, that.unit_);
        target_ = GLenum{0};
        std::swap(target_, that.target_);
        name_ = that.name_;
        oldValue_ = that.oldValue_;
    }
    return *this;
}

TexEnv::TexEnv(TexEnv&& rhs)
    : unit_(rhs.unit_), target_(rhs.target_), name_(rhs.name_), oldValue_(rhs.oldValue_) {
    rhs.target_ = GLenum{0};
}

TexEnv::TexEnv(const TextureUnit& unit, GLenum target, GLenum name, GLint value)
    : unit_(unit.getEnum()), target_(target), name_(name), oldValue_{} {
    glGetTexEnviv(target_, name_, &oldValue_);
    glTexEnvi(target_, name_, value);
    TextureUnit::setZeroUnit();
}

TexEnv::~TexEnv() {
    if (unit_ != GLenum{0} && target_ != GLenum{0}) {
        glActiveTexture(unit_);
        glTexEnvi(target_, name_, oldValue_);
        TextureUnit::setZeroUnit();
    }
}

BlendModeState::BlendModeState(GLenum srcRGB, GLenum srcAlpha, GLenum dstRGB, GLenum dstAlpha)
    : GlBoolState(GL_BLEND, srcRGB != GL_NONE || srcAlpha != GL_NONE)
    , curr_{.src = {.rgb = static_cast<GLint>(srcRGB), .alpha = static_cast<GLint>(srcAlpha)},
            .dst = {.rgb = static_cast<GLint>(dstRGB), .alpha = static_cast<GLint>(dstAlpha)}}
    , old_{} {
    if (state_) {
        glGetIntegerv(GL_BLEND_SRC_RGB, &old_.src.rgb);
        glGetIntegerv(GL_BLEND_DST_RGB, &old_.dst.rgb);
        glGetIntegerv(GL_BLEND_SRC_ALPHA, &old_.src.alpha);
        glGetIntegerv(GL_BLEND_DST_ALPHA, &old_.dst.alpha);
        if (old_.src.rgb != curr_.src.rgb || old_.dst.rgb != curr_.dst.rgb ||
            old_.src.alpha != curr_.src.alpha || old_.dst.alpha != curr_.dst.alpha) {
            glBlendFuncSeparate(
                static_cast<GLenum>(curr_.src.rgb), static_cast<GLenum>(curr_.dst.rgb),
                static_cast<GLenum>(curr_.src.alpha), static_cast<GLenum>(curr_.dst.alpha));
        }
    }
}

BlendModeState::BlendModeState(GLenum srcMode, GLenum dstMode)
    : BlendModeState{srcMode, srcMode, dstMode, dstMode} {}

BlendModeState& BlendModeState::operator=(BlendModeState&& that) {
    if (this != &that) {
        GlBoolState::operator=(std::move(that));
        curr_ = that.curr_;
        old_ = that.old_;
        that.curr_ = that.old_;
    }
    return *this;
}

BlendModeState::BlendModeState(BlendModeState&& rhs)
    : GlBoolState(std::move(rhs)), curr_(rhs.curr_), old_(rhs.old_) {
    rhs.curr_ = rhs.old_;
}

BlendModeState::~BlendModeState() {
    if (state_ && (old_.src.rgb != curr_.src.rgb || old_.dst.rgb != curr_.dst.rgb ||
                   old_.src.alpha != curr_.src.alpha || old_.dst.alpha != curr_.dst.alpha)) {
        glBlendFuncSeparate(static_cast<GLenum>(old_.src.rgb), static_cast<GLenum>(old_.dst.rgb),
                            static_cast<GLenum>(old_.src.alpha),
                            static_cast<GLenum>(old_.dst.alpha));
    }
}

BlendModeEquationState::BlendModeEquationState(GLenum srcRGB, GLenum srcAlpha, GLenum dstRGB,
                                               GLenum dstAlpha, GLenum eqnRGB, GLenum eqnAlpha)
    : BlendModeState(srcRGB, srcAlpha, dstRGB, dstAlpha)
    , curr_{.rgb = static_cast<GLint>(eqnRGB), .alpha = static_cast<GLint>(eqnAlpha)}
    , old_{} {
    if (state_) {
        glGetIntegerv(GL_BLEND_EQUATION_RGB, &old_.rgb);
        glGetIntegerv(GL_BLEND_EQUATION_ALPHA, &old_.alpha);
    }
    if (old_.rgb != curr_.rgb || old_.alpha != curr_.alpha) {
        glBlendEquationSeparate(static_cast<GLenum>(curr_.rgb), static_cast<GLenum>(curr_.alpha));
    }
}

BlendModeEquationState::BlendModeEquationState(GLenum srcMode, GLenum dstMode, GLenum eqn)
    : BlendModeEquationState{srcMode, srcMode, dstMode, dstMode, eqn, eqn} {}

BlendModeEquationState& BlendModeEquationState::operator=(BlendModeEquationState&& that) {
    if (this != &that) {
        BlendModeState::operator=(std::move(that));
        curr_ = that.curr_;
        old_ = that.old_;
        that.curr_ = that.old_;
    }
    return *this;
}

BlendModeEquationState::BlendModeEquationState(BlendModeEquationState&& rhs)
    : BlendModeState(std::move(rhs)), curr_(rhs.curr_), old_(rhs.old_) {
    rhs.curr_ = rhs.old_;
}

BlendModeEquationState::~BlendModeEquationState() {
    if (state_ && (old_.rgb != curr_.rgb || old_.alpha != curr_.alpha)) {
        glBlendEquationSeparate(static_cast<GLenum>(old_.rgb), static_cast<GLenum>(old_.alpha));
    }
}

ClearColor::ClearColor(vec4 color) : oldColor_{} {
    vec4 value{0};
    glGetFloatv(GL_COLOR_CLEAR_VALUE, glm::value_ptr(value));
    if (value != color) {
        oldColor_.value = value;
        glClearColor(color.x, color.y, color.z, color.w);
    }
}

ClearColor::~ClearColor() {
    if (oldColor_.value) {
        glClearColor(oldColor_.value->x, oldColor_.value->y, oldColor_.value->z,
                     oldColor_.value->w);
    }
}

ClearDepth::ClearDepth(float depth) : oldDepth_() {
    float value{0};
    glGetFloatv(GL_DEPTH_CLEAR_VALUE, &value);
    if (value != depth) {
        oldDepth_.value = value;
        glClearDepth(depth);
    }
}

ClearDepth::~ClearDepth() {
    if (oldDepth_.value) {
        glClearDepth(*oldDepth_.value);
    }
}

ViewportState::ViewportState(GLint x, GLint y, GLsizei width, GLsizei height)
    : oldCoords_{Viewport{}} {
    oldCoords_.value->get();
    glViewport(x, y, width, height);
}

ViewportState::ViewportState(const ivec4& coords)
    : ViewportState(coords.x, coords.y, coords.z, coords.w) {}

ViewportState::~ViewportState() {
    if (oldCoords_.value) {
        oldCoords_.value->set();
    }
}

void Viewport::get() { glGetIntegerv(GL_VIEWPORT, view_.data()); }

void Viewport::set() { glViewport(x(), y(), width(), height()); }

ScissorState::ScissorState(GLint x, GLint y, GLsizei width, GLsizei height)
    : oldBox_{ScissorBox{}} {
    oldBox_.value->get();
    glScissor(x, y, width, height);
}

ScissorState::ScissorState(const ivec4& coords)
    : ScissorState{coords.x, coords.y, coords.z, coords.w} {}

ScissorState::~ScissorState() {
    if (oldBox_.value) {
        oldBox_.value->set();
    }
}

void ScissorBox::get() { glGetIntegerv(GL_SCISSOR_BOX, box_.data()); }

void ScissorBox::set() { glScissor(x(), y(), width(), height()); }

ColorMaskState::ColorMaskState(GLboolean red, GLboolean green, GLboolean blue, GLboolean alpha)
    : oldMask_{ColorMask{}} {
    oldMask_.value->get();
    glColorMask(red, green, blue, alpha);
}

ColorMaskState::ColorMaskState(const bvec4& mask)
    : ColorMaskState{mask.x, mask.y, mask.z, mask.w} {}

ColorMaskState::~ColorMaskState() {
    if (oldMask_.value) {
        oldMask_.value->set();
    }
}

void ColorMask::get() { glGetBooleanv(GL_COLOR_WRITEMASK, mask_.data()); }

void ColorMask::set() { glColorMask(red(), green(), blue(), alpha()); }

ColorMaskiState::ColorMaskiState(GLuint buf, GLboolean red, GLboolean green, GLboolean blue,
                                 GLboolean alpha)
    : buf_{buf}, oldMask_{ColorMask{}} {
    oldMask_.value->get();
    glColorMaski(buf_, red, green, blue, alpha);
}

ColorMaskiState::ColorMaskiState(GLuint buf, const bvec4& mask)
    : ColorMaskiState{buf, mask.x, mask.y, mask.z, mask.w} {}

ColorMaskiState::~ColorMaskiState() {
    if (oldMask_.value) {
        oldMask_.value->set();
    }
}

void ColorMaski::get() {
    // save the state of all draw buffers
    GLint maxDrawBuffers = 8;
    glGetIntegerv(GL_MAX_DRAW_BUFFERS, &maxDrawBuffers);
    std::vector<GLenum> drawBuffers(static_cast<size_t>(maxDrawBuffers), GL_NONE);
    for (int i = 0; i < maxDrawBuffers; ++i) {
        GLint value = 0;
        glGetIntegerv(static_cast<GLenum>(static_cast<unsigned int>(GL_DRAW_BUFFER0) +
                                          static_cast<unsigned int>(i)),
                      &value);
        drawBuffers[i] = static_cast<GLenum>(value);
    }

    glDrawBuffer(static_cast<GLenum>(buf_));
    glGetBooleanv(GL_COLOR_WRITEMASK, mask_.data());

    // restore draw buffers
    glDrawBuffers(maxDrawBuffers, drawBuffers.data());
}

void ColorMaski::set() { glColorMaski(buf_, red(), green(), blue(), alpha()); }

GLfloat validateLineWidth(GLfloat width) {
    float s_sizes[2];
    glGetFloatv(GL_SMOOTH_LINE_WIDTH_RANGE, s_sizes);
    width = std::max(width, s_sizes[0]);
    width = std::min(width, s_sizes[1]);
    return width;
}

}  // namespace inviwo::utilgl
