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

#include <modules/basegl/processors/planegizmo.h>

#include <inviwo/core/interaction/events/event.h>
#include <inviwo/core/interaction/events/keyboardkeys.h>
#include <inviwo/core/properties/buttonproperty.h>
#include <inviwo/core/util/exception.h>
#include <inviwo/core/util/glmvec.h>

#include <glm/geometric.hpp>
#include <glm/gtc/epsilon.hpp>

#include <optional>
#include <ranges>

namespace inviwo {

const ProcessorInfo PlaneGizmo::processorInfo_{
    "org.inviwo.PlaneGizmo",                                       // Class identifier
    "Plane Gizmo",                                                 // Display name
    "Coordinate Transforms",                                       // Category
    CodeState::Experimental,                                       // Code state
    Tags::CPU | Tag{"Gizmo"} | Tag{"Interaction"} | Tag{"Plane"},  // Tags
    R"(Create a list of planes in world space, where each plane can be adjusted with an
    interactive gizmo. The planes are output directly and the gizmos of all planes can be
    rendered with a single Gizmo Renderer. The gizmo origin is located at the plane point and the
    plane normal corresponds to the z axis of the gizmo.)"_unindentHelp,
};

const ProcessorInfo& PlaneGizmo::getProcessorInfo() const { return processorInfo_; }

namespace {

std::unique_ptr<Property> planePrefab() {
    auto plane = std::make_unique<CompositeProperty>("plane", "Plane");
    plane->addProperty(
        std::make_unique<BoolProperty>("enabled", "Enabled", "Output the plane"_help, true));
    plane->addProperty(std::make_unique<BoolProperty>(
        "showGizmo", "Show Gizmo", "Show the interaction gizmo of the plane"_help, true));
    plane->addProperty(std::make_unique<DoubleVec3Property>(
        "point", "Point", "A point on the plane in world space"_help, dvec3{0.0},
        std::pair{dvec3{-10.0}, ConstraintBehavior::Ignore},
        std::pair{dvec3{10.0}, ConstraintBehavior::Ignore}, dvec3{0.001}));
    plane->addProperty(std::make_unique<DoubleVec3Property>(
        "normal", "Normal", "Normal of the plane in world space"_help, dvec3{0.0, 0.0, 1.0},
        std::pair{dvec3{-1.0}, ConstraintBehavior::Ignore},
        std::pair{dvec3{1.0}, ConstraintBehavior::Ignore}, dvec3{0.001}));
    plane->addProperty(std::make_unique<ButtonProperty>("flipNormal", "Flip Normal",
                                                        "Flips the normal directions"_help));
    return plane;
}

template <typename T>
T* getChild(CompositeProperty* composite, std::string_view identifier) {
    if (auto* p = dynamic_cast<T*>(composite->getPropertyByIdentifier(identifier))) {
        return p;
    }
    throw Exception(SourceContext{}, "PlaneGizmo: plane property '{}' is missing '{}'",
                    composite->getIdentifier(), identifier);
}

std::optional<Plane> toPlane(const DoubleVec3Property& point, const DoubleVec3Property& normal) {
    const dvec3 n = normal.get();
    if (glm::length(n) == 0.0 || !glm::all(glm::isfinite(n))) return std::nullopt;
    return Plane{point.get(), n};
}

}  // namespace

PlaneGizmo::PlaneGizmo()
    : Processor{}
    , planesOutport_{"planes", "The planes in world space"_help}
    , gizmoOutport_{"gizmo", "Gizmos of all planes, connect to a Gizmo Renderer"_help}
    , gizmoType_{"gizmoType", "Gizmo Type",
                 OptionPropertyState<GizmoType>{
                     .options = {{"none", "None", GizmoType::None},
                                 {"move", "Move", GizmoType::Move},
                                 {"rotate", "Rotate", GizmoType::Rotate},
                                 {"moveRotate", "Move & Rotate", GizmoType::MoveRotate}},
                     .help = "Sets the type of interaction gizmo"_help}
                     .setSelectedValue(GizmoType::MoveRotate)}
    , alignWithPlane_{"alignWithPlane", "Align Gizmo with Plane",
                      "If enabled, the gizmo axes are aligned with the plane, i.e. the z axis "
                      "corresponds to the plane normal. Otherwise the gizmo axes are aligned with "
                      "the world axes"_help,
                      true}
    , camera_{"camera", "Camera"}
    , planes_{"planes",
              "Planes",
              "List of planes, each with an individual gizmo"_help,
              [] {
                  std::vector<std::unique_ptr<Property>> prefabs;
                  prefabs.push_back(planePrefab());
                  return prefabs;
              }(),
              0,
              ListPropertyUIFlag::Add | ListPropertyUIFlag::Remove,
              InvalidationLevel::InvalidOutput}
    , interaction_{"interaction", "Interaction"}
    , cancelInteractionEvent_{"cancel",
                              "Cancel Interaction",
                              "Shortcut to cancel an interaction"_help,
                              [](Event*) { /* dummy, handled in invokeEvent() */ },
                              IvwKey::Escape,
                              KeyState::Press,
                              KeyModifiers{flags::none}}
    , toggleAllShortcut_{"toggleAll",
                         "Toggle Gizmos",
                         "Shortcut to toggle between showing the move & rotate gizmos and hiding "
                         "all gizmos"_help,
                         [this](Event* e) {
                             gizmoType_.setSelectedValue(gizmoType_.getSelectedValue() ==
                                                                 GizmoType::None
                                                             ? GizmoType::MoveRotate
                                                             : GizmoType::None);
                             e->markAsUsed();
                         },
                         IvwKey::Q,
                         KeyState::Press,
                         KeyModifiers{flags::none}}
    , toggleMoveShortcut_{"toggleMove",
                          "Toggle Move",
                          "Shortcut to toggle the move handles of the gizmos"_help,
                          [this](Event* e) {
                              const auto type = gizmoType_.getSelectedValue();
                              gizmoType_.setSelectedValue(gizmoutil::gizmoTypeFrom(
                                  !gizmoutil::hasMove(type), gizmoutil::hasRotate(type)));
                              e->markAsUsed();
                          },
                          IvwKey::M,
                          KeyState::Press,
                          KeyModifiers{flags::none}}
    , toggleRotateShortcut_{"toggleRotate",
                            "Toggle Rotate",
                            "Shortcut to toggle the rotation handles of the gizmos"_help,
                            [this](Event* e) {
                                const auto type = gizmoType_.getSelectedValue();
                                gizmoType_.setSelectedValue(gizmoutil::gizmoTypeFrom(
                                    gizmoutil::hasMove(type), !gizmoutil::hasRotate(type)));
                                e->markAsUsed();
                            },
                            IvwKey::R,
                            KeyState::Press,
                            KeyModifiers{flags::none}}
    , toggleAlignmentShortcut_{"toggleAlignment",
                               "Toggle Plane Alignment",
                               "Shortcut to toggle between aligning the gizmos with the planes "
                               "and with the world axes"_help,
                               [this](Event* e) {
                                   alignWithPlane_.set(!alignWithPlane_.get());
                                   e->markAsUsed();
                               },
                               IvwKey::A,
                               KeyState::Press,
                               KeyModifiers{flags::none}} {

    addPorts(planesOutport_, gizmoOutport_);

    interaction_.addProperties(cancelInteractionEvent_, toggleAllShortcut_, toggleMoveShortcut_,
                               toggleRotateShortcut_, toggleAlignmentShortcut_);
    interaction_.setCollapsed(true);
    addProperties(gizmoType_, alignWithPlane_, camera_, planes_, interaction_);

    planes_.PropertyOwnerObservable::addObserver(this);
    planes_.constructProperty(0);
}

PlaneGizmo::~PlaneGizmo() { planes_.PropertyOwnerObservable::removeObserver(this); }

void PlaneGizmo::onDidAddProperty(Property* property, size_t) {
    if (property->getOwner() == &planes_ && !items_.contains(property)) {
        addItem(property);
        // ListProperty::insertProperty() does not correctly invalidate the composite property,
        // see issue #2166
        invalidate(InvalidationLevel::InvalidOutput);
    }
}

void PlaneGizmo::onWillRemoveProperty(Property* property, size_t) {
    if (property->getOwner() == &planes_) {
        items_.erase(property);
    }
}

void PlaneGizmo::onDidRemoveProperty(PropertyOwner* owner, Property*, size_t) {
    if (owner == &planes_) {
        // ListProperty::removeProperty() does not correctly invalidate the composite property,
        // see issue #2166
        invalidate(InvalidationLevel::InvalidOutput);
    }
}

auto PlaneGizmo::addItem(Property* property) -> PlaneItem& {
    auto* composite = dynamic_cast<CompositeProperty*>(property);
    if (!composite) {
        throw Exception(SourceContext{}, "PlaneGizmo: unexpected plane property '{}'",
                        property->getIdentifier());
    }

    auto gizmo = std::make_unique<Gizmo>(this, [this]() -> const Camera& { return camera_.get(); });
    // write any change of the gizmo back to the plane properties
    gizmo->onInvalidate([this, property]() {
        if (syncing_) return;
        const auto it = items_.find(property);
        if (it == items_.end()) return;
        const auto& item = it->second;
        const dmat4 basis = item.gizmo->getBasis();
        item.point->set(dvec3{basis[3]});
        item.normal->set(glm::normalize(dvec3{basis[2]}));
        invalidate(InvalidationLevel::InvalidOutput);
    });

    auto [it, inserted] = items_.insert_or_assign(
        property, PlaneItem{.composite = composite,
                            .enabled = getChild<BoolProperty>(composite, "enabled"),
                            .showGizmo = getChild<BoolProperty>(composite, "showGizmo"),
                            .point = getChild<DoubleVec3Property>(composite, "point"),
                            .normal = getChild<DoubleVec3Property>(composite, "normal"),
                            .flipNormal = getChild<ButtonProperty>(composite, "flipNormal"),
                            .gizmo = std::move(gizmo)});
    it->second.flipNormal->onChange(
        [normal = it->second.normal]() { normal->set(normal->get() * -1.0); });
    return it->second;
}

void PlaneGizmo::syncGizmo(PlaneItem& item) {
    const auto plane = toPlane(*item.point, *item.normal);
    if (!plane) return;

    const auto space = alignWithPlane_ ? CoordinateSpace::Model : CoordinateSpace::World;
    const dmat4 basis = item.gizmo->getBasis();

    // Only reset the gizmo basis if the plane was changed externally to keep any in-plane
    // rotation of the gizmo.
    constexpr double eps = 1.0e-9;
    const bool matching =
        glm::all(glm::epsilonEqual(dvec3{basis[3]}, plane->getPoint(), eps)) &&
        glm::all(glm::epsilonEqual(glm::normalize(dvec3{basis[2]}), plane->getNormal(), eps));

    if (!matching || item.gizmo->getSpace() != space) {
        syncing_ = true;
        item.gizmo->setBasis(matching ? basis : plane->inPlaneBasis(), space);
        syncing_ = false;
    }
}

void PlaneGizmo::process() {
    auto planes = std::make_shared<std::vector<Plane>>();
    auto gizmos = std::make_shared<std::vector<GizmoData>>();

    for (auto* property : planes_) {
        auto it = items_.find(property);
        auto& item = it != items_.end() ? it->second : addItem(property);

        item.gizmo->setType(gizmoType_.getSelectedValue());
        syncGizmo(item);

        if (!item.enabled->get()) continue;
        const auto plane = toPlane(*item.point, *item.normal);
        if (!plane) continue;

        planes->push_back(*plane);
        if (item.showGizmo->get() && gizmoType_.getSelectedValue() != GizmoType::None) {
            gizmos->push_back(item.gizmo->getData());
        }
    }

    planesOutport_.setData(planes);
    gizmoOutport_.setData(gizmos);
}

void PlaneGizmo::invokeEvent(Event* e) {
    if ((*cancelInteractionEvent_.getEventMatcher())(e)) {
        for (auto& item : items_ | std::views::values) {
            item.gizmo->cancelInteraction();
        }
        e->markAsUsed();
    }

    if (!e->hasBeenUsed()) {
        Processor::invokeEvent(e);
    }
}

}  // namespace inviwo
