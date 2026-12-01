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

#include <modules/base/processors/lightsourceprocessor.h>

#include <inviwo/core/datastructures/camera/camera.h>
#include <inviwo/core/datastructures/light/lightsource.h>
#include <inviwo/core/interaction/events/event.h>
#include <inviwo/core/interaction/events/gestureevent.h>
#include <inviwo/core/interaction/events/gesturestate.h>
#include <inviwo/core/interaction/events/mousebuttons.h>
#include <inviwo/core/interaction/events/mouseevent.h>
#include <inviwo/core/processors/processorstate.h>
#include <inviwo/core/processors/processortags.h>
#include <inviwo/core/properties/constraintbehavior.h>
#include <inviwo/core/properties/invalidationlevel.h>
#include <inviwo/core/properties/propertysemantics.h>
#include <inviwo/core/util/glmmat.h>

#include <glm/geometric.hpp>
#include <glm/gtx/norm.hpp>
#include <glm/gtx/transform.hpp>

namespace inviwo {

const ProcessorInfo LightSourceProcessor::processorInfo_{
    "org.inviwo.LightSourceProcessor",  // Class identifier
    "Light Source",                     // Display name
    "Light source",                     // Category
    CodeState::Stable,                  // Code state
    Tags::CPU,                          // Tags
    R"(Creates a light source of the selected type:
    - **Area**: a planar light of the given size, emitting light in all directions from the plane.
    - **Spot**: a cone of light, with the given cone radius and fall off angles.
    - **Point**: a sphere of the given radius, spreading light uniformly in all directions.
    - **Directional**: parallel light rays from an infinite plane.

    The light is positioned at the given position and directed towards the origin when the
    position is given in world space, and towards the camera look-to point when given in view
    space. The light can optionally be moved with the mouse using the interaction events.)"_unindentHelp,
};
const ProcessorInfo& LightSourceProcessor::getProcessorInfo() const { return processorInfo_; }

LightSourceProcessor::LightSourceProcessor()
    : Processor()
    , outport_("lightSource", "The light source"_help)
    , lightType_("lightType", "Type",
                 OptionPropertyState<LightSourceType>{
                     .options =
                         {
                             {"area", "Area", LightSourceType::Area},
                             {"spot", "Spot", LightSourceType::SpotLight},
                             {"point", "Point", LightSourceType::Point},
                             {"directional", "Directional", LightSourceType::Directional},
                         },
                     .help = "The type of light source to create"_help}
                     .setSelectedValue(LightSourceType::Point))
    , camera_("camera", "Camera", vec3(0.0f, 0.0f, -2.0f), vec3(0.0f, 0.0f, 0.0f),
              vec3(0.0f, 1.0f, 0.0f), nullptr, InvalidationLevel::Valid)
    , lightPosition_("lightPosition", "Light Source Position", "Center point of light source"_help,
                     vec3(-2.f, -50.f, 90.f), CoordinateSpace::World, &camera_,
                     PropertySemantics::LightPosition)
    , lighting_("lighting", "Light Parameters")
    , lightDiffuse_("lightDiffuse", "Color",
                    util::ordinalColor(vec3{1.0f})
                        .set("Flux density per solid angle, W*s*r^-1 (intensity)"_help))
    , lightPower_("lightPower", "Light power (%)",
                  util::ordinalLength(50.f).set("Increases/decreases light strength"_help))
    , lightEnabled_("lightEnabled", "Enabled", "Turn light on or off"_help, true)
    , radius_("lightSize", "Light radius",
              util::ordinalLength(1.5f, 3.0f)
                  .set("Radius of the sphere used to determine the size of the point light"_help))
    , areaSize_("areaSize", "Light size",
                util::ordinalLength(vec2(1.5f, 1.5f), 3.0f)
                    .set("Width and height of the area light in world space"_help))
    , coneRadiusAngle_("lightConeRadiusAngle", "Cone Radius Angle",
                       "Cone radius angle of the spot light in degrees"_help, 30.f,
                       {1.f, ConstraintBehavior::Immutable}, {90.f, ConstraintBehavior::Immutable})
    , coneFallOffAngle_("lightFallOffAngle", "Fall Off Angle",
                        "Fall off angle of the spot light in degrees"_help, 5.f,
                        {0.f, ConstraintBehavior::Immutable}, {30.f, ConstraintBehavior::Immutable})
    , interactionHandler_(&lightPosition_, &camera_)
    , trackball_{"trackball", "Light Trackball", &interactionHandler_} {

    addPort(outport_);

    trackball_.allowHorizontalPanning_.set(false);
    trackball_.allowVerticalPanning_.set(false);
    trackball_.allowRecenterView_.set(false);

    for (auto* p : {&trackball_.wheelZoom_}) {
        if (auto* m = dynamic_cast<WheelEventMatcher*>(p->getEventMatcher())) {
            m->setModifiers(m->modifiers() | KeyModifier::Control);
        }
    }
    for (auto* p : {&trackball_.mouseRotate_, &trackball_.mouseZoom_, &trackball_.mousePan_,
                    &trackball_.mouseReset_}) {
        if (auto* m = dynamic_cast<MouseEventMatcher*>(p->getEventMatcher())) {
            m->setModifiers(m->modifiers() | KeyModifier::Control);
        }
    }
    for (auto* p :
         {&trackball_.moveUp_, &trackball_.moveDown_, &trackball_.moveForward_,
          &trackball_.moveBackward_, &trackball_.moveLeft_, &trackball_.moveRight_,
          &trackball_.stepRotateUp_, &trackball_.stepRotateDown_, &trackball_.stepRotateLeft_,
          &trackball_.stepRotateRight_, &trackball_.stepZoomIn_, &trackball_.stepZoomOut_,
          &trackball_.stepPanUp_, &trackball_.stepPanDown_, &trackball_.stepPanLeft_,
          &trackball_.stepPanRight_}) {
        if (auto* m = dynamic_cast<KeyboardEventMatcher*>(p->getEventMatcher())) {
            m->setModifiers(m->modifiers() | KeyModifier::Control);
        }
    }
    trackball_.setCurrentStateAsDefault();

    lighting_.addProperties(lightDiffuse_, lightPower_, lightEnabled_, radius_, areaSize_,
                            coneRadiusAngle_, coneFallOffAngle_);
    addProperties(lightType_, lightPosition_, lighting_, camera_, trackball_);

    lightType_.onChange([this]() { updateVisibility(); });
    updateVisibility();
}

LightSourceProcessor::~LightSourceProcessor() = default;

void LightSourceProcessor::updateVisibility() {
    const auto type = lightType_.get();
    radius_.setVisible(type == LightSourceType::Point);
    areaSize_.setVisible(type == LightSourceType::Area);
    coneRadiusAngle_.setVisible(type == LightSourceType::SpotLight);
    coneFallOffAngle_.setVisible(type == LightSourceType::SpotLight);
}

light::Variant LightSourceProcessor::makeLight() const {
    switch (lightType_.get()) {
        case LightSourceType::Area: return light::Area{.size = dvec2{areaSize_.get()}};
        case LightSourceType::SpotLight:
            return light::Spot{.coneRadiusAngle = coneRadiusAngle_.get(),
                               .coneFallOffAngle = coneFallOffAngle_.get()};
        case LightSourceType::Point:       return light::Point{.radius = radius_.get()};
        case LightSourceType::Directional: return light::Directional{};
    }
    return light::Point{};
}

void LightSourceProcessor::process() {
    const dvec3 pos{lightPosition_.get(CoordinateSpace::World)};
    const dvec3 dir{-lightPosition_.getDirection(CoordinateSpace::World)};

    // Offset by 0.5 to get to texture coordinates
    outport_.setData(std::make_shared<LightSource>(light::Parameters{
        .light = makeLight(),
        .intensity = dvec3{lightPower_.get() * lightDiffuse_.get()},
        .enabled = lightEnabled_.get(),
        .modelMatrix = glm::translate(dvec3{0.5}),
        .worldMatrix = getLightTransformationMatrix(pos, dir),
    }));
}

namespace {

/**
 * Orthonormal basis [right, up, view] for a view direction and an approximate up vector.
 */
dmat3 viewBasis(const dvec3& view, const dvec3& up) {
    const dvec3 v = glm::normalize(view);
    const dvec3 r = glm::normalize(glm::cross(up, v));
    return dmat3{r, glm::cross(v, r), v};
}

}  // namespace

LightTrackballObject::LightTrackballObject(PositionProperty* lightPosition, CameraProperty* camera)
    : TrackballObject{}, lightPosition_(lightPosition), camera_(camera) {}

LightTrackballObject::~LightTrackballObject() = default;

dvec3 LightTrackballObject::lightPosition() const {
    return dvec3{lightPosition_->get(CoordinateSpace::World)};
}
void LightTrackballObject::setLightPosition(const dvec3& pos) {
    lightPosition_->updatePosition(vec3{pos}, CoordinateSpace::World);
}

dvec3 LightTrackballObject::getLookTo() const { return camera_->getLookTo(); }
dvec3 LightTrackballObject::getLookFrom() const { return camera_->getLookFrom(); }
dvec3 LightTrackballObject::getLookUp() const { return camera_->getLookUp(); }

dvec3 LightTrackballObject::getLookFromMinValue() const { return camera_->lookFrom_.getMinValue(); }
dvec3 LightTrackballObject::getLookFromMaxValue() const { return camera_->lookFrom_.getMaxValue(); }
dvec3 LightTrackballObject::getLookToMinValue() const { return camera_->lookTo_.getMinValue(); }
dvec3 LightTrackballObject::getLookToMaxValue() const { return camera_->lookTo_.getMaxValue(); }

double LightTrackballObject::getNearPlaneDist() const { return camera_->getNearPlaneDist(); }
double LightTrackballObject::getFarPlaneDist() const { return camera_->getFarPlaneDist(); }

TrackballObject& LightTrackballObject::setLookTo(dvec3 lookTo) {
    return setLook(getLookFrom(), lookTo, getLookUp());
}
TrackballObject& LightTrackballObject::setLookFrom(dvec3 lookFrom) {
    return setLook(lookFrom, getLookTo(), getLookUp());
}
TrackballObject& LightTrackballObject::setLookUp(dvec3 lookUp) {
    return setLook(getLookFrom(), getLookTo(), lookUp);
}

TrackballObject& LightTrackballObject::setLook(dvec3 lookFrom, dvec3 lookTo, dvec3 lookUp) {
    // The trackball wants to rotate the camera frame by R (and translate it by lookTo - camTo).
    // The camera stays put, so apply the inverse to the light: it moves like a point in the scene.
    const dvec3 camTo = camera_->getLookTo();
    const dvec3 oldView = camera_->getLookFrom() - camTo;
    const dvec3 newView = lookFrom - lookTo;
    if (glm::length2(oldView) == 0.0 || glm::length2(newView) == 0.0) return *this;

    const dmat3 oldBasis = viewBasis(oldView, camera_->getLookUp());
    const dmat3 newBasis = viewBasis(newView, lookUp);
    const dmat3 inverseRotation = oldBasis * glm::transpose(newBasis);

    setLightPosition(lookTo + inverseRotation * (lightPosition() - camTo));
    return *this;
}

void LightTrackballObject::zoom(const ZoomOptions& opts) {
    // Move the light towards / away from the camera look-to point
    const dvec3 to = camera_->getLookTo();
    const dvec3 direction = lightPosition() - to;
    setLightPosition(lightPosition() - direction * opts.factor.y);
}

dvec3 LightTrackballObject::getWorldPosFromNormalizedDeviceCoords(const dvec3& ndcCoords) const {
    return camera_->getWorldPosFromNormalizedDeviceCoords(ndcCoords);
}

dvec3 LightTrackballObject::getNormalizedDeviceFromNormalizedScreenAtFocusPointDepth(
    const dvec2& normalizedScreenCoord) const {
    return camera_->getNormalizedDeviceFromNormalizedScreenAtFocusPointDepth(normalizedScreenCoord);
}

}  // namespace inviwo
