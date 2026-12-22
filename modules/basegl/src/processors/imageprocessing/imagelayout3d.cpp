/*********************************************************************************
 *
 * Inviwo - Interactive Visualization Workshop
 *
 * Copyright (c) 2022 Inviwo Foundation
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

#include <modules/basegl/processors/imageprocessing/imagelayout3d.h>
#include <inviwo/core/util/assertion.h>
#include <inviwo/core/util/rendercontext.h>
#include <inviwo/core/util/raiiutils.h>
#include <inviwo/core/util/stringconversion.h>
#include <inviwo/core/util/formats.h>
#include <inviwo/core/datastructures/geometry/mesh.h>
#include <inviwo/core/datastructures/image/image.h>
#include <inviwo/core/datastructures/image/layer.h>
#include <inviwo/core/datastructures/spatialdata.h>
#include <inviwo/core/datastructures/camera/perspectivecamera.h>
#include <inviwo/core/interaction/events/resizeevent.h>
#include <inviwo/core/interaction/events/mouseevent.h>
#include <inviwo/core/interaction/events/pickingevent.h>
#include <inviwo/core/interaction/events/wheelevent.h>
#include <inviwo/core/interaction/events/gestureevent.h>
#include <inviwo/core/interaction/events/touchevent.h>

#include <modules/opengl/texture/textureunit.h>   // for TextureUnitContainer
#include <modules/opengl/texture/textureutils.h>  // for bindAndSetUniforms
#include <modules/opengl/openglutils.h>
#include <modules/opengl/buffer/framebufferobject.h>
#include <modules/opengl/openglexception.h>
#include <modules/opengl/image/imagegl.h>
#include <modules/opengl/image/layergl.h>
#include <modules/opengl/shader/stringshaderresource.h>

#include <glm/gtx/transform.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <optional>

namespace inviwo {

// The Class Identifier has to be globally unique. Use a reverse DNS naming scheme
const ProcessorInfo ImageLayout3D::processorInfo_{
    "org.inviwo.ImageLayout3D",  // Class identifier
    "Image Layout 3D",           // Display name
    "Image Operation",           // Category
    CodeState::Experimental,     // Code state
    Tags::GL,                    // Tags
    R"(Places input images on transformed planes, each with its own resolution and transform.
    Each plane is composited behind, in front of, or according to its depth relative to the
    optional input image. Planes on the same side are composited in list order. Interaction
    goes to the topmost nontransparent image, or to the input when nothing is visible.)"_unindentHelp};

const ProcessorInfo& ImageLayout3D::getProcessorInfo() const { return processorInfo_; }

namespace {

std::unique_ptr<OptionPropertyInt> makeBlendMode() {
    return std::make_unique<OptionPropertyInt>(
        "blendMode", "Blend with Input",
        std::vector<OptionPropertyIntOption>{
            {"behind", "Behind", 0}, {"front", "In Front", 1}, {"depth", "Depth-Based", 2}},
        1);
}

std::vector<std::unique_ptr<Property>> prefab() {
    std::vector<std::unique_ptr<Property>> res;

    auto comp = std::make_unique<CompositeProperty>("inport", "Image Inport");
    comp->addProperty(std::make_unique<TransformationList>("transform", "Transform"));
    comp->addProperty(
        std::make_unique<FloatVec2Property>("size", "World Size", vec2{2}, vec2{-100}, vec2{100}));
    comp->addProperty(std::make_unique<IntSize2Property>("imageSize", "Image Size", size2_t{512},
                                                         size2_t{1}, size2_t{4000}));
    comp->addProperty(makeBlendMode());

    res.push_back(std::move(comp));

    return res;
}

class Plane : public SpatialEntity {
public:
    Plane() = default;
    Plane(const mat4& transform, const vec2& size)
        : SpatialEntity{transform * glm::scale(vec3{size.x, size.y, 1.0})} {}
    virtual Plane* clone() const override { return new Plane{*this}; }

    virtual const Axis* getAxis(size_t) const override { return nullptr; }
};

struct PlaneHit {
    dvec2 position;
};

std::optional<PlaneHit> intersectPlane(const mat4& dataToClip, dvec2 pos) {
    const dmat4 matrix{dataToClip};
    const auto determinant = glm::determinant(matrix);
    if (!std::isfinite(determinant) || determinant == 0.0) return std::nullopt;

    const auto inverse = glm::inverse(matrix);
    const auto ndc = 2.0 * pos - 1.0;
    const auto nearH = inverse * dvec4{ndc, -1.0, 1.0};
    const auto farH = inverse * dvec4{ndc, 1.0, 1.0};
    if (nearH.w == 0.0 || farH.w == 0.0) return std::nullopt;
    const dvec3 near{dvec3{nearH} / nearH.w};
    const dvec3 far{dvec3{farH} / farH.w};
    const auto direction = far - near;
    if (direction.z == 0.0) return std::nullopt;
    const auto t = -near.z / direction.z;
    const auto point = near + t * direction;
    const dvec2 uv = (dvec2{point} + 1.0) * 0.5;
    if (!std::isfinite(t) || !std::isfinite(uv.x) || !std::isfinite(uv.y)) return std::nullopt;
    return PlaneHit{uv};
}

size2_t imagePixel(const Image& image, dvec2 pos) {
    const auto dimensions = image.getDimensions();
    const auto clamped = glm::clamp(pos, dvec2{0.0}, dvec2{1.0});
    return glm::min(size2_t{clamped * dvec2{dimensions}}, dimensions - size2_t{1});
}

double imageDepth(const Image& image, dvec2 pos) {
    return 2.0 * image.readPixel(imagePixel(image, pos), LayerType::Depth).x - 1.0;
}

constexpr std::string_view vertexShader = util::trim(R"(
uniform mat4 dataToClip;
out vec2 texCoord;
  
void main() {
    texCoord = in_TexCoord.xy;
    gl_Position = dataToClip * in_Vertex;
}
)");

constexpr std::string_view fragmentShader = util::trim(R"(
uniform sampler2D imageColor;
uniform sampler2D imagePicking;
uniform sampler2D imageDepth;
uniform sampler2D inputDepth;
uniform bool hasInput;
uniform int blendMode;
uniform float sourceId;
uniform bool frontPass;
uniform vec2 outputDimensions;
in vec2 texCoord;
layout(location = 2) out vec4 SourceData;
 
void main() {
    bool front = blendMode == 1;
    if (blendMode == 2) {
        front = true;
        if (hasInput) {
            ivec2 dims = textureSize(inputDepth, 0);
            ivec2 pixel = clamp(ivec2(gl_FragCoord.xy / outputDimensions * vec2(dims)),
                                ivec2(0), dims - 1);
            front = gl_FragCoord.z <= texelFetch(inputDepth, pixel, 0).r;
        }
    }
    if (front != frontPass) discard;
    vec4 color = texture(imageColor, texCoord);
    if (color.a == 0.0) discard;
    FragData0 = color;
    PickingData = texture(imagePicking, texCoord);
    ivec2 dims = textureSize(imageDepth, 0);
    ivec2 pixel = clamp(ivec2(texCoord * vec2(dims)), ivec2(0), dims - 1);
    SourceData = vec4(sourceId, 2.0 * texelFetch(imageDepth, pixel, 0).r - 1.0, 0, 0);
}
)");

constexpr std::string_view vertexShaderInput = util::trim(R"(
out vec2 texCoord;

void main() {
    texCoord = in_TexCoord.xy;
    gl_Position = in_Vertex;
}
)");

constexpr std::string_view fragmentShaderInput = util::trim(R"(
uniform sampler2D imageColor;
uniform sampler2D imagePicking;
uniform sampler2D imageDepth;
in vec2 texCoord;
layout(location = 2) out vec4 SourceData;
 
void main() {
    vec4 color = texture(imageColor, texCoord);
    if (color.a == 0) {
        discard;
    }
    FragData0 = color;
    PickingData = texture(imagePicking, texCoord);
    SourceData = vec4(0);
    gl_FragDepth = texture(imageDepth, texCoord).r;
}
)");

}  // namespace

namespace detail {

bool ImageLayoutPortList::move(Property* property, size_t newIndex) {
    struct ResetMoving {
        bool* moving;
        explicit ResetMoving(bool* moving) : moving{moving} {}
        ~ResetMoving() { *moving = false; }
        ResetMoving(const ResetMoving&) = delete;
        ResetMoving& operator=(const ResetMoving&) = delete;
        ResetMoving(ResetMoving&&) = delete;
        ResetMoving& operator=(ResetMoving&&) = delete;
    };
    moving_ = true;
    const ResetMoving reset{&moving_};
    return ListProperty::move(property, newIndex);
}

DynImagePort::DynImagePort(ImageLayout3D* layoutProcessor, std::string_view identifier,
                           TransformationList* aTransform, FloatVec2Property* aSize,
                           IntSize2Property* anImageSize, OptionPropertyInt* aBlendMode)
    : layoutProcessor{layoutProcessor}
    , port{std::make_unique<ImageInport>(identifier, identifier)}
    , transform{aTransform}
    , size{aSize}
    , imageSize{anImageSize}
    , blendMode{aBlendMode}
    , sizeCallback{imageSize->onChangeScoped([this]() {
        rendercontext::activateDefault();
        ResizeEvent e{imageSize->get()};
        port->propagateEvent(&e);
    })}
    , picking{} {

    port->setOptional(true);
    port->onConnect([p = port.get(), s = imageSize]() {
        rendercontext::activateDefault();
        ResizeEvent e{s->get()};
        p->propagateEvent(&e);
    });
    layoutProcessor->addPort(*port, "InsetImages");
}

DynImagePort::DynImagePort(DynImagePort&& rhs) noexcept
    : layoutProcessor{std::exchange(rhs.layoutProcessor, nullptr)}
    , port{std::exchange(rhs.port, nullptr)}
    , transform{rhs.transform}
    , size{rhs.size}
    , imageSize{rhs.imageSize}
    , blendMode{rhs.blendMode}
    , sizeCallback{imageSize->onChangeScoped([this]() {
        rendercontext::activateDefault();
        ResizeEvent e{imageSize->get()};
        port->propagateEvent(&e);
    })}
    , picking{std::move(rhs.picking)} {}

DynImagePort& DynImagePort::operator=(DynImagePort&& that) noexcept {
    if (this != &that) {
        std::swap(that.layoutProcessor, layoutProcessor);
        std::swap(that.port, port);
        std::swap(that.size, size);
        std::swap(that.transform, transform);
        std::swap(that.imageSize, imageSize);
        std::swap(that.blendMode, blendMode);

        sizeCallback = imageSize->onChangeScoped([this]() {
            rendercontext::activateDefault();
            ResizeEvent e{imageSize->get()};
            port->propagateEvent(&e);
        });
        that.sizeCallback.reset();

        std::swap(that.picking, picking);
    }
    return *this;
}

DynImagePort::~DynImagePort() {
    if (port) layoutProcessor->removePort(port.get());
}

}  // namespace detail

ImageLayout3D::ImageLayout3D()
    : Processor{}
    , outport_{"outport", "Resulting layout of input images"_help}
    , inport_{"input", "Image composited with the inset planes."_help}
    , ports_{"port", "Ports", R"(Add and remove image ports for layout.)"_help, {prefab()}}
    , camera_{"camera", "Camera"}
    , shader_{{{ShaderType::Vertex,
                std::make_shared<StringShaderResource>("ImageLayout3D.vert", vertexShader)},
               {ShaderType::Fragment,
                std::make_shared<StringShaderResource>("ImageLayout3D.frag", fragmentShader)}},
              Shader::Build::Yes}
    , shaderInput_{{{ShaderType::Vertex, std::make_shared<StringShaderResource>(
                                             "ImageLayout3DInput.vert", vertexShaderInput)},
                    {ShaderType::Fragment, std::make_shared<StringShaderResource>(
                                               "ImageLayout3DInput.frag", fragmentShaderInput)}},
                   Shader::Build::Yes} {

    addPorts(outport_, inport_);
    inport_.setOptional(true);
    inport_.onConnect([this]() {
        rendercontext::activateDefault();
        ResizeEvent e{outport_.getDimensions()};
        inport_.propagateEvent(&e);
    });
    addProperties(ports_, camera_);

    ports_.PropertyOwnerObservable::addObserver(this);
}

ImageLayout3D::~ImageLayout3D() { ports_.PropertyOwnerObservable::removeObserver(this); }

void ImageLayout3D::onDidAddProperty(Property* property, size_t index) {
    if (ports_.isMoving()) {
        const auto it = std::ranges::find_if(vecPorts_, [property](const auto& port) {
            return port.port->getIdentifier() == property->getIdentifier();
        });
        IVW_ASSERT(it != vecPorts_.end(), "moved property should have a port");
        const auto target =
            vecPorts_.begin() + static_cast<decltype(vecPorts_)::difference_type>(index);
        if (it < target) {
            std::rotate(it, it + 1, target + 1);
        } else if (target < it) {
            std::rotate(target, it, it + 1);
        }
        return;
    }

    auto* comp = dynamic_cast<CompositeProperty*>(property);
    IVW_ASSERT(comp, "comp should always exist");
    auto* transform =
        dynamic_cast<TransformationList*>(comp->getPropertyByIdentifier("transform"));
    IVW_ASSERT(transform, "transform should always exist");
    auto* size =
        dynamic_cast<FloatVec2Property*>(comp->getPropertyByIdentifier("size"));
    IVW_ASSERT(size, "size should always exist");
    auto* imageSize =
        dynamic_cast<IntSize2Property*>(comp->getPropertyByIdentifier("imageSize"));
    IVW_ASSERT(imageSize, "imageSize should always exist");
    auto* blendMode = comp->getProperty<OptionPropertyInt>("blendMode");
    if (!blendMode) {
        auto newBlendMode = makeBlendMode();
        blendMode = newBlendMode.get();
        comp->addProperty(std::move(newBlendMode));
    }

    vecPorts_.emplace(vecPorts_.begin() +
                          static_cast<decltype(vecPorts_)::difference_type>(index),
                      this, property->getIdentifier(), transform, size, imageSize, blendMode);
}

void ImageLayout3D::onWillRemoveProperty(Property*, size_t index) {
    if (ports_.isMoving()) return;
    auto* port = vecPorts_[index].port.get();
    for (auto& source : interactionPorts_) {
        if (source == port) source = nullptr;
    }
    if (mouseCapture_ == port) mouseCapture_ = nullptr;
    if (gestureCapture_ == port) gestureCapture_ = nullptr;
    std::erase_if(pickingPorts_, [port](const auto& entry) { return entry.second == port; });
    std::erase_if(touchCapture_, [port](const auto& entry) { return entry.second == port; });
    vecPorts_.erase(vecPorts_.begin() +
                    static_cast<decltype(vecPorts_)::difference_type>(index));
    invalidate(InvalidationLevel::InvalidResources);
}

// NOLINTNEXTLINE(readability-function-cognitive-complexity)
void ImageLayout3D::propagateEvent(Event* event, Outport* source) {
    if (!event->markAsVisited(this)) return;
    invokeEvent(event);
    if (event->hasBeenUsed()) return;

    if (event->getAs<ResizeEvent>()) {
        bool used = false;
        if (event->shouldPropagateTo(&inport_, this, source)) {
            inport_.propagateEvent(event);
            used |= event->markAsUnused();
        }
        for (auto& port : vecPorts_) {
            ResizeEvent e{port.imageSize->get()};
            port.port->propagateEvent(&e);
            used |= e.hasBeenUsed();
        }
        event->setUsed(used);
        return;
    }

    const auto findInset = [&](ImageInport* input) -> detail::DynImagePort* {
        const auto it = std::ranges::find_if(
            vecPorts_, [input](const auto& port) { return port.port.get() == input; });
        return it == vecPorts_.end() ? nullptr : &*it;
    };
    const auto map = [&](detail::DynImagePort& port, dvec2 position) {
        const Plane plane{port.transform->getMatrix(), port.size->get()};
        return intersectPlane(plane.getCoordinateTransformer(camera_.get()).getDataToClipMatrix(),
                              position);
    };
    struct SourceSample {
        size_t id;
        ImageInport* port;
        double depth;
    };
    std::optional<std::pair<dvec2, SourceSample>> lastSample;
    const auto sampleAt = [&](dvec2 position) -> std::optional<SourceSample> {
        if (!interactionReady_ || !std::isfinite(position.x) || !std::isfinite(position.y) ||
            glm::any(glm::lessThan(position, dvec2{0.0})) ||
            glm::any(glm::greaterThan(position, dvec2{1.0}))) {
            return std::nullopt;
        }
        if (lastSample && lastSample->first == position) return lastSample->second;
        const auto dimensions = interactionImage_->getDimensions();
        const auto pixel = interactionImage_->readPixel(
            size2_t{position * dvec2{dimensions - size2_t{1}}}, LayerType::Color);
        if (!std::isfinite(pixel.x) || pixel.x < 0 ||
            pixel.x > static_cast<double>(interactionPorts_.size()) ||
            std::floor(pixel.x) != pixel.x) {
            throw Exception("Invalid ImageLayout3D interaction source");
        }
        const auto id = static_cast<size_t>(pixel.x);
        const SourceSample sample{
            .id = id, .port = id == 0 ? nullptr : interactionPorts_[id - 1], .depth = pixel.y};
        lastSample = std::pair{position, sample};
        return sample;
    };
    const auto targetAt = [&](dvec2 position) -> ImageInport* {
        if (const auto sample = sampleAt(position)) {
            if (sample->id != 0) {
                return sample->port && sample->port->isReady() ? sample->port : nullptr;
            }
            if (inport_.isReady()) return &inport_;
        }
        return nullptr;
    };
    const auto depthAt = [&](detail::DynImagePort& port, dvec2 position, dvec2 imagePosition) {
        if (const auto sample = sampleAt(position); sample && sample->port == port.port.get()) {
            return sample->depth;
        }
        // A captured inset can be outside the output or obscured by another source.
        return imageDepth(*port.port->getData(), imagePosition);
    };
    const auto mappedEvent = [&](InteractionEvent* input,
                                 detail::DynImagePort& port) -> std::unique_ptr<InteractionEvent> {
        if (!port.port->isReady()) return nullptr;
        const auto image = port.port->getData();
        std::unique_ptr<InteractionEvent> result{input->clone()};
        if (auto* mouse = dynamic_cast<MouseInteractionEvent*>(result.get())) {
            const auto position = mouse->posNormalized();
            const auto hit = map(port, position);
            if (!hit) return nullptr;
            mouse->setCanvasSize(uvec2{image->getDimensions()});
            mouse->setPosNormalized(hit->position);
            mouse->setDepth(depthAt(port, position, hit->position));
        } else if (auto* gesture = result->getAs<GestureEvent>()) {
            const auto position = gesture->screenPosNormalized();
            const auto hit = map(port, position);
            if (!hit) return nullptr;
            gesture->setCanvasSize(uvec2{image->getDimensions()});
            gesture->setScreenPosNormalized(hit->position);
            gesture->setDepth(depthAt(port, position, hit->position));
        } else if (auto* touch = result->getAs<TouchEvent>()) {
            for (auto& point : touch->touchPoints()) {
                const auto position = point.posNormalized();
                const auto hit = map(port, position);
                const auto previous = map(port, point.prevPosNormalized());
                const auto pressed = map(port, point.pressedPosNormalized());
                if (!hit || !previous || !pressed) return nullptr;
                point.setCanvasSize(uvec2{image->getDimensions()});
                point.setPosNormalized(hit->position);
                point.setPrevPosNormalized(previous->position);
                point.setPressedPosNormalized(pressed->position);
                point.setDepth(depthAt(port, position, hit->position));
            }
        } else {
            return nullptr;
        }
        return result;
    };
    const auto propagate = [&](ImageInport* port, Event* e) {
        if (port && e->shouldPropagateTo(port, this, source)) port->propagateEvent(e);
    };
    const auto propagateInteraction = [&](ImageInport* port, InteractionEvent* e) {
        if (auto* inset = findInset(port)) {
            if (auto mapped = mappedEvent(e, *inset)) {
                propagate(port, mapped.get());
                e->markAsVisited(*mapped);
                if (mapped->hasBeenUsed()) e->markAsUsed();
            }
        } else {
            propagate(port, e);
        }
    };

    if (auto* picking = event->getAs<PickingEvent>()) {
        const auto id = picking->getGlobalPickingId();
        const auto previousPort = pickingPorts_.find(id);
        const auto captured = picking->getPressState() != PickingPressState::None ||
                              !picking->getPressItems().empty() ||
                              picking->getHoverState() == PickingHoverState::Exit;
        ImageInport* port = nullptr;
        if (captured && previousPort != pickingPorts_.end()) {
            port = previousPort->second;
        } else if (picking->getHoverState() != PickingHoverState::Exit) {
            port = targetAt(picking->getPosition());
        }
        if (auto* inset = findInset(port)) {
            if (auto mapped = mappedEvent(picking->getEvent(), *inset)) {
                auto& state = inset->picking[id];
                const auto mapNDC = [&](dvec3 ndc) {
                    const auto position = (dvec2{ndc} + 1.0) * 0.5;
                    if (const auto hit = map(*inset, position)) {
                        return dvec3{2.0 * hit->position - 1.0,
                                     depthAt(*inset, position, hit->position)};
                    }
                    return state.prev;
                };
                const auto previous =
                    previousPort != pickingPorts_.end() && previousPort->second == port
                        ? state.prev
                        : mapNDC(picking->getPreviousNDC());
                const auto current = [&]() -> dvec3 {
                    if (const auto* mouse = dynamic_cast<MouseInteractionEvent*>(mapped.get())) {
                        return mouse->ndc();
                    } else if (const auto* gesture = mapped->getAs<GestureEvent>()) {
                        return gesture->ndc();
                    } else if (const auto* touch = mapped->getAs<TouchEvent>()) {
                        return touch->centerNDC();
                    }
                    return mapNDC(picking->getNDC());
                }();
                if (picking->getPressState() == PickingPressState::Press &&
                    state.state == PickingPressState::None) {
                    state.pres = current;
                    state.state = PickingPressState::Press;
                }
                PickingEvent remapped{picking->getPickingAction(),
                                      mapped.get(),
                                      picking->getState(),
                                      picking->getPressState(),
                                      picking->getPressItem(),
                                      picking->getHoverState(),
                                      picking->getPressItems(),
                                      picking->getGlobalPickingId(),
                                      picking->getCurrentGlobalPickingId(),
                                      picking->getPressedGlobalPickingId(),
                                      picking->getPreviousGlobalPickingId(),
                                      state.pres,
                                      previous};
                remapped.markAsVisited(*picking);
                propagate(port, &remapped);
                picking->markAsVisited(remapped);
                if (remapped.hasBeenUsed()) picking->markAsUsed();
                state.prev = current;
                if (picking->getPressState() == PickingPressState::Release &&
                    picking->getPressItems().empty()) {
                    state.state = PickingPressState::None;
                }
                if (picking->getState() == PickingState::Finished) inset->picking.erase(id);
            }
        } else {
            propagate(port, picking);
        }
        if (picking->getState() == PickingState::Finished) {
            pickingPorts_.erase(id);
        } else if (port) {
            pickingPorts_[id] = port;
        }
        return;
    }

    if (auto* mouse = event->getAs<MouseEvent>()) {
        if (!mousePressed_ && !mouse->buttonState().empty()) {
            mousePressed_ = true;
            mouseCapture_ = targetAt(mouse->posNormalized());
        }
        auto* port = mousePressed_ ? mouseCapture_ : targetAt(mouse->posNormalized());
        propagateInteraction(port, mouse);
        if (mousePressed_ && mouse->buttonState().empty()) {
            mousePressed_ = false;
            mouseCapture_ = nullptr;
        }
        return;
    }
    if (auto* wheel = event->getAs<WheelEvent>()) {
        propagateInteraction(mousePressed_ ? mouseCapture_ : targetAt(wheel->posNormalized()),
                             wheel);
        return;
    }
    if (auto* gesture = event->getAs<GestureEvent>()) {
        if (gesture->state() == GestureState::Started) {
            gestureCapture_ = targetAt(gesture->screenPosNormalized());
        }
        propagateInteraction(gestureCapture_, gesture);
        if (gesture->state() == GestureState::Finished ||
            gesture->state() == GestureState::Canceled) {
            gestureCapture_ = nullptr;
        }
        return;
    }
    if (auto* touch = event->getAs<TouchEvent>()) {
        std::vector<std::pair<ImageInport*, std::vector<TouchPoint>>> grouped;
        for (const auto& point : touch->touchPoints()) {
            if (point.state() == TouchState::Started) {
                touchCapture_[point.id()] = targetAt(point.posNormalized());
            }
            if (const auto it = touchCapture_.find(point.id()); it != touchCapture_.end()) {
                if (it->second) {
                    const auto group = std::ranges::find_if(
                        grouped, [&port = it->second](const auto& entry) {
                            return entry.first == port;
                        });
                    if (group == grouped.end()) {
                        grouped.emplace_back(it->second, std::vector<TouchPoint>{point});
                    } else {
                        group->second.push_back(point);
                    }
                }
                if (point.state() == TouchState::Finished) touchCapture_.erase(it);
            }
        }
        std::vector<int> usedPoints;
        const TouchEvent original{*touch};
        for (auto& [port, points] : grouped) {
            TouchEvent subevent{original};
            subevent.setTouchPoints(points);
            propagateInteraction(port, &subevent);
            touch->markAsVisited(subevent);
            if (subevent.hasBeenUsed()) {
                for (const auto& point : points) usedPoints.push_back(point.id());
            }
        }
        std::erase_if(touch->touchPoints(), [&](const auto& point) {
            return std::ranges::find(usedPoints, point.id()) != usedPoints.end();
        });
        if (touch->touchPoints().empty() && !usedPoints.empty()) touch->markAsUsed();
        return;
    }

    bool used = false;
    for (auto* inport : getInports()) {
        if (event->shouldPropagateTo(inport, this, source)) {
            inport->propagateEvent(event);
            used |= event->markAsUnused();
        }
    }
    event->setUsed(used);
}

void ImageLayout3D::process() {
    interactionReady_ = false;
    const auto dimensions = outport_.getDimensions();
    if (!interactionImage_ || interactionImage_->getDimensions() != dimensions) {
        cache_.clear();
        interactionImage_ = std::make_unique<Image>(dimensions, DataVec2Float32::get());
    }
    auto* interactionGL = interactionImage_->getEditableRepresentation<ImageGL>();
    interactionPorts_.clear();
    for (auto& port : vecPorts_) interactionPorts_.push_back(port.port.get());

    auto&& [fbo, image] = [&]() -> decltype(auto) {
        const auto unused = std::ranges::find_if(
            cache_, [](const auto& entry) { return entry.second.use_count() == 1; });
        if (unused != cache_.end()) return *unused;

        auto image = std::make_shared<Image>(dimensions, outport_.getDataFormat());
        auto* imageGL = image->getEditableRepresentation<ImageGL>();
        FrameBufferObject fbo;
        const utilgl::Activate activateFbo{&fbo};
        fbo.attachColorTexture(imageGL->getColorLayerGL()->getTexture().get(), 0);
        fbo.attachColorTexture(imageGL->getPickingLayerGL()->getTexture().get(), 1);
        fbo.attachColorTexture(interactionGL->getColorLayerGL()->getTexture().get(), 2);
        fbo.attachTexture(imageGL->getDepthLayerGL()->getTexture().get(), GL_DEPTH_ATTACHMENT);
        constexpr std::array<GLenum, 3> buffers{GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT1,
                                                GL_COLOR_ATTACHMENT2};
        glDrawBuffers(static_cast<GLsizei>(buffers.size()), buffers.data());
        if (const auto status = fbo.status(); status != GL_FRAMEBUFFER_COMPLETE) {
            throw OpenGLException(SourceContext{}, "Framebuffer ({}) incomplete: {}", fbo.getID(),
                                  utilgl::framebufferStatusToString(status));
        }
        return cache_.emplace_back(std::move(fbo), std::move(image));
    }();

    {
        image->getEditableRepresentation<ImageGL>();
        const utilgl::Activate activateFbo{&fbo};
        const utilgl::ViewportState viewport{0, 0, static_cast<GLsizei>(dimensions.x),
                                             static_cast<GLsizei>(dimensions.y)};
        const utilgl::DepthMaskState depthMask{GL_TRUE};
        utilgl::clearCurrentTarget();
        const std::array<float, 4> clearSource{0, 0, 0, 0};
        glClearBufferfv(GL_COLOR, 2, clearSource.data());

        const utilgl::GlBoolState depthTest{GL_DEPTH_TEST, true};
        const auto pickingBlend = glIsEnabledi(GL_BLEND, 1);
        const auto sourceBlend = glIsEnabledi(GL_BLEND, 2);
        const util::OnScopeExit restoreBlend{[pickingBlend, sourceBlend]() {
            if (pickingBlend) {
                glEnablei(GL_BLEND, 1);
            } else {
                glDisablei(GL_BLEND, 1);
            }
            if (sourceBlend) {
                glEnablei(GL_BLEND, 2);
            } else {
                glDisablei(GL_BLEND, 2);
            }
        }};
        const utilgl::BlendModeState blend{GL_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA,
                                           GL_ONE_MINUS_SRC_ALPHA};
        glDisablei(GL_BLEND, 1);
        glDisablei(GL_BLEND, 2);
        const auto drawInsets = [&](bool front) {
            shader_.activate();
            const TextureUnit inputDepthUnit;
            const bool hasInput = inport_.isReady();
            if (hasInput) {
                utilgl::bindDepthTexture(inport_, inputDepthUnit);
                shader_.setUniform("inputDepth", inputDepthUnit);
            }
            shader_.setUniform("hasInput", hasInput);
            shader_.setUniform("frontPass", front);
            shader_.setUniform("outputDimensions", vec2{dimensions});
            for (size_t i = 0; i < vecPorts_.size(); ++i) {
                auto& port = vecPorts_[i];
                if (!port.port->isReady()) continue;
                TextureUnitContainer units;
                utilgl::bindAndSetUniforms(shader_, units, *port.port->getData(), "image",
                                           ImageType::ColorDepthPicking);
                const Plane p{port.transform->getMatrix(), port.size->get()};
                const auto dataToClip =
                    p.getCoordinateTransformer(camera_.get()).getDataToClipMatrix();
                shader_.setUniform("dataToClip", dataToClip);
                shader_.setUniform("blendMode", port.blendMode->get());
                shader_.setUniform("sourceId", static_cast<float>(i + 1));
                utilgl::singleDrawImagePlaneRect();
            }
            Shader::deactivate();
        };

        drawInsets(false);
        if (inport_.isReady()) {
            shaderInput_.activate();
            TextureUnitContainer units;
            utilgl::bindAndSetUniforms(shaderInput_, units, *inport_.getData(), "image",
                                       ImageType::ColorDepthPicking);
            utilgl::singleDrawImagePlaneRect();
            Shader::deactivate();
        }
        drawInsets(true);
    }
    // Publishing as const prevents resize events from modifying a retained output.
    outport_.setData(std::shared_ptr<const Image>{image});
    interactionReady_ = true;
}

}  // namespace inviwo
