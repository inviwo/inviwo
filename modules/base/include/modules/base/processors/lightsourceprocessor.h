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

#pragma once

#include <modules/base/basemoduledefine.h>

#include <inviwo/core/datastructures/light/lightsource.h>
#include <inviwo/core/interaction/interactionhandler.h>
#include <inviwo/core/interaction/trackball.h>
#include <inviwo/core/interaction/trackballobject.h>
#include <inviwo/core/ports/dataoutport.h>
#include <inviwo/core/processors/processor.h>
#include <inviwo/core/processors/processorinfo.h>
#include <inviwo/core/properties/boolproperty.h>
#include <inviwo/core/properties/cameraproperty.h>
#include <inviwo/core/properties/compositeproperty.h>
#include <inviwo/core/properties/optionproperty.h>
#include <inviwo/core/properties/ordinalproperty.h>
#include <inviwo/core/properties/positionproperty.h>
#include <inviwo/core/util/glmvec.h>
#include <inviwo/core/util/enumtraits.h>

#include <cstdint>

namespace inviwo {

class Camera;
class Event;

/**
 * Lets a Trackball move a light source around the look-to point of a camera.
 *
 * The Trackball computes its rotations in the frame of its TrackballObject, assuming that the
 * object is the viewpoint the mouse events come from. Hence this object exposes the frame of
 * @p camera (not the light) to the trackball, and when the trackball asks for a new look, the
 * rotation it implies is applied inversely to the light position, so that the light moves with the
 * mouse like any other object in the scene would.
 */
class IVW_MODULE_BASE_API LightTrackballObject : public TrackballObject {
public:
    LightTrackballObject(PositionProperty* lightPosition, CameraProperty* camera);
    virtual ~LightTrackballObject();

    // Necessary for trackball
    [[nodiscard]] virtual dvec3 getLookTo() const override;
    [[nodiscard]] virtual dvec3 getLookFrom() const override;
    [[nodiscard]] virtual dvec3 getLookUp() const override;

    virtual TrackballObject& setLookTo(dvec3 lookTo) override;
    virtual TrackballObject& setLookFrom(dvec3 lookFrom) override;
    virtual TrackballObject& setLookUp(dvec3 lookUp) override;

    [[nodiscard]] virtual dvec3 getLookFromMinValue() const override;
    [[nodiscard]] virtual dvec3 getLookFromMaxValue() const override;

    [[nodiscard]] virtual dvec3 getLookToMinValue() const override;
    [[nodiscard]] virtual dvec3 getLookToMaxValue() const override;

    virtual TrackballObject& setLook(dvec3 lookFrom, dvec3 lookTo, dvec3 lookUp) override;

    [[nodiscard]] virtual double getNearPlaneDist() const override;
    [[nodiscard]] virtual double getFarPlaneDist() const override;

    virtual void zoom(const ZoomOptions& opts) override;

    [[nodiscard]] virtual dvec3 getWorldPosFromNormalizedDeviceCoords(
        const dvec3& ndcCoords) const override;
    [[nodiscard]] virtual dvec3 getNormalizedDeviceFromNormalizedScreenAtFocusPointDepth(
        const dvec2& normalizedScreenCoord) const override;

private:
    dvec3 lightPosition() const;
    void setLightPosition(const dvec3& pos);

    PositionProperty* lightPosition_;
    CameraProperty* camera_;
};

/**
 * Produces a LightSource of the selected type (area, spot, point, or directional). The light is
 * placed at the given position and directed towards the origin in world space, or towards the
 * camera look-to point when the position is given in view space.
 */
class IVW_MODULE_BASE_API LightSourceProcessor : public Processor {
public:
    LightSourceProcessor();
    virtual ~LightSourceProcessor();

    virtual const ProcessorInfo& getProcessorInfo() const override;
    static const ProcessorInfo processorInfo_;

protected:
    virtual void process() override;

private:
    light::Variant makeLight() const;
    void updateVisibility();

    DataOutport<LightSource> outport_;

    OptionProperty<LightSourceType> lightType_;
    CameraProperty camera_;
    PositionProperty lightPosition_;
    CompositeProperty lighting_;
    FloatVec3Property lightDiffuse_;
    FloatProperty lightPower_;
    BoolProperty lightEnabled_;
    // Point
    FloatProperty radius_;
    // Area
    FloatVec2Property areaSize_;
    // Spot
    FloatProperty coneRadiusAngle_;
    FloatProperty coneFallOffAngle_;

    LightTrackballObject interactionHandler_;
    Trackball trackball_;
};

}  // namespace inviwo
