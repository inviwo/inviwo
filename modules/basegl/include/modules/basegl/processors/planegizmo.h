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

#pragma once

#include <modules/basegl/baseglmoduledefine.h>

#include <inviwo/core/datastructures/geometry/plane.h>
#include <inviwo/core/processors/processor.h>
#include <inviwo/core/ports/dataoutport.h>
#include <inviwo/core/properties/boolproperty.h>
#include <inviwo/core/properties/cameraproperty.h>
#include <inviwo/core/properties/compositeproperty.h>
#include <inviwo/core/properties/eventproperty.h>
#include <inviwo/core/properties/listproperty.h>
#include <inviwo/core/properties/optionproperty.h>
#include <inviwo/core/properties/propertyownerobserver.h>

#include <modules/basegl/interaction/gizmo.h>

#include <memory>
#include <unordered_map>
#include <vector>

namespace inviwo {

class Event;
class ButtonProperty;

/**
 * Creates a list of planes in world space that can be adjusted with interactive gizmos. The planes
 * are output directly, together with the gizmo data of each plane for rendering with a
 * GizmoRenderer.
 */
class IVW_MODULE_BASEGL_API PlaneGizmo : public Processor, public PropertyOwnerObserver {
public:
    PlaneGizmo();
    PlaneGizmo(const PlaneGizmo&) = delete;
    PlaneGizmo(PlaneGizmo&&) = delete;
    PlaneGizmo& operator=(const PlaneGizmo&) = delete;
    PlaneGizmo& operator=(PlaneGizmo&&) = delete;
    virtual ~PlaneGizmo();

    virtual void process() override;
    virtual void invokeEvent(Event* e) override;

    virtual const ProcessorInfo& getProcessorInfo() const override;
    static const ProcessorInfo processorInfo_;

private:
    virtual void onDidAddProperty(Property* property, size_t index) override;
    virtual void onWillRemoveProperty(Property* property, size_t index) override;
    virtual void onDidRemoveProperty(PropertyOwner* owner, Property* property,
                                     size_t index) override;

    struct PlaneItem {
        CompositeProperty* composite;
        BoolProperty* enabled;
        BoolProperty* showGizmo;
        DoubleVec3Property* point;
        DoubleVec3Property* normal;
        ButtonProperty* flipNormal;
        std::unique_ptr<Gizmo> gizmo;
    };

    PlaneItem& addItem(Property* property);
    void syncGizmo(PlaneItem& item);

    DataOutport<std::vector<Plane>> planesOutport_;
    DataOutport<std::vector<GizmoData>> gizmoOutport_;

    OptionProperty<GizmoType> gizmoType_;
    BoolProperty alignWithPlane_;
    CameraProperty camera_;
    ListProperty planes_;
    CompositeProperty interaction_;
    EventProperty cancelInteractionEvent_;
    EventProperty toggleAllShortcut_;
    EventProperty toggleMoveShortcut_;
    EventProperty toggleRotateShortcut_;
    EventProperty toggleAlignmentShortcut_;

    std::unordered_map<Property*, PlaneItem> items_;
    bool syncing_ = false;
};

}  // namespace inviwo
