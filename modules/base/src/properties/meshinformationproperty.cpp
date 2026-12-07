/*********************************************************************************
 *
 * Inviwo - Interactive Visualization Workshop
 *
 * Copyright (c) 2019-2026 Inviwo Foundation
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

#include <modules/base/properties/meshinformationproperty.h>

#include <inviwo/core/algorithm/markdown.h>
#include <inviwo/core/datastructures/camera/camera.h>
#include <inviwo/core/datastructures/geometry/geometrytype.h>
#include <inviwo/core/datastructures/geometry/mesh.h>
#include <inviwo/core/properties/boolcompositeproperty.h>
#include <inviwo/core/properties/compositeproperty.h>
#include <inviwo/core/properties/invalidationlevel.h>
#include <inviwo/core/properties/ordinalproperty.h>
#include <inviwo/core/properties/propertysemantics.h>
#include <inviwo/core/properties/stringproperty.h>
#include <inviwo/core/properties/templateproperty.h>
#include <inviwo/core/properties/valuewrapper.h>
#include <inviwo/core/util/foreacharg.h>
#include <inviwo/core/util/glm.h>
#include <inviwo/core/util/glmmat.h>
#include <inviwo/core/util/glmvec.h>
#include <inviwo/core/util/stringconversion.h>
#include <inviwo/core/util/zip.h>
#include <modules/base/algorithm/dataminmax.h>
#include <modules/base/properties/bufferinformationproperty.h>

#include <algorithm>
#include <cstddef>
#include <limits>
#include <memory>
#include <utility>
#include <vector>

#include <glm/mat3x3.hpp>
#include <glm/mat4x4.hpp>
#include <glm/vec3.hpp>
#include <glm/vec4.hpp>
#include <glm/gtx/transform.hpp>

namespace inviwo {
namespace {

constexpr auto transforms = util::generateTransforms(
    std::array{CoordinateSpace::Data, CoordinateSpace::Model, CoordinateSpace::World});

std::array<DoubleMat4Property, 6> transformProps() {
    return util::make_array<6>([](auto index) {
        auto [from, to] = transforms[index];
        return DoubleMat4Property{
            fmt::format("{}2{}", from, to), fmt::format("{} To {}", from, to),
            util::ordinalMatrix(dmat4{1.0}).setInc(0.001).set(InvalidationLevel::Valid)};
    });
}

}  // namespace

std::string_view MeshInformationProperty::getClassIdentifier() const { return classIdentifier; }

MeshInformationProperty::MeshInformationProperty(std::string_view identifier,
                                                 std::string_view displayName,
                                                 InvalidationLevel invalidationLevel,
                                                 PropertySemantics semantics)
    : CompositeProperty{identifier, displayName, "Information about a mesh and its buffers"_help,
                        invalidationLevel, std::move(semantics)}
    , defaultMeshInfo_{"defaultMeshInfo", "Default Mesh Info"}
    , defaultDrawType_{"defaultDrawType", "Draw Type"}
    , defaultConnectivity_{"defaultConnectivity", "Connectivity"}
    , numBuffers_("numBuffers", "Number of Buffers", 0, 0, std::numeric_limits<size_t>::max(), 1,
                  InvalidationLevel::Valid, PropertySemantics::Text)
    , numIndexBuffers_("numIndexBuffers", "Number of Index Buffers", 0, 0,
                       std::numeric_limits<size_t>::max(), 1, InvalidationLevel::Valid,
                       PropertySemantics::Text)

    , transformations_{"transformations", "Transformations"}
    , modelTransform_{"modelTransform_", "Model Transform",
                      util::ordinalMatrix(dmat4{1.0}).setInc(0.001).set(InvalidationLevel::Valid)}
    , worldTransform_{"worldTransform_", "World Transform",
                      util::ordinalMatrix(dmat4{1.0}).setInc(0.001).set(InvalidationLevel::Valid)}
    , basis_{"basis", "Basis",
             util::ordinalMatrix(dmat3{1.0}).setInc(0.001).set(InvalidationLevel::Valid)}
    , offset_{"offset", "Offset",
              util::ordinalSymmetricVector(dvec3{0.0})
                  .setInc(dvec3{0.001})
                  .set(InvalidationLevel::Valid)
                  .set(PropertySemantics::Text)}
    , spaceTransforms_{transformProps()}

    , meshProperties_{"meshProperties", "Mesh Properties", false}
    , min_{"minPos", "Minimum Pos",
           util::ordinalSymmetricVector(dvec3{0.0})
               .setInc(dvec3{0.001})
               .set(InvalidationLevel::Valid)
               .set(PropertySemantics::Text)}
    , max_{"maxPos", "Maximum Pos",
           util::ordinalSymmetricVector(dvec3{0.0})
               .setInc(dvec3{0.001})
               .set(InvalidationLevel::Valid)
               .set(PropertySemantics::Text)}
    , extent_{"extent", "Extent",
              util::ordinalSymmetricVector(dvec3{0.0})
                  .setInc(dvec3{0.001})
                  .set(InvalidationLevel::Valid)
                  .set(PropertySemantics::Text)}
    , dataBoundingBox_{"dataBoundingBox", "Data Bounding Box",
                       util::ordinalMatrix(dmat4{1.0}).setInc(0.001).set(InvalidationLevel::Valid)}
    , modelBoundingBox_{"modelBoundingBox", "Model Bounding Box",
                        util::ordinalMatrix(dmat4{1.0}).setInc(0.001).set(InvalidationLevel::Valid)}
    , worldBoundingBox_{"worldBoundingBox", "World Bounding Box",
                        util::ordinalMatrix(dmat4{1.0}).setInc(0.001).set(InvalidationLevel::Valid)}

    , buffers_{"buffers", "Buffers"}
    , indexBuffers_{"indexBuffers", "Index Buffers"} {

    util::for_each_in_tuple(
        [](auto& e) {
            e.setReadOnly(true);
            e.setSerializationMode(PropertySerializationMode::None);
        },
        props());

    defaultMeshInfo_.addProperties(defaultDrawType_, defaultConnectivity_);
    transformations_.addProperties(modelTransform_, worldTransform_, basis_, offset_);
    meshProperties_.addProperties(min_, max_, extent_, dataBoundingBox_, modelBoundingBox_,
                                  worldBoundingBox_);
    addProperties(defaultMeshInfo_, numBuffers_, numIndexBuffers_, transformations_,
                  meshProperties_, buffers_, indexBuffers_);

    for (auto& transform : spaceTransforms_) {
        transform.setReadOnly(true);
        transformations_.addProperty(transform);
    }

    util::for_each_in_tuple([](auto& e) { e.setCollapsed(true); }, compositeProps());

    CompositeProperty::setAllPropertiesCurrentStateAsDefault();
}

MeshInformationProperty::MeshInformationProperty(const MeshInformationProperty& rhs)
    : CompositeProperty(rhs)
    , defaultMeshInfo_(rhs.defaultMeshInfo_)
    , defaultDrawType_(rhs.defaultDrawType_)
    , defaultConnectivity_(rhs.defaultConnectivity_)
    , numBuffers_(rhs.numBuffers_)
    , numIndexBuffers_(rhs.numIndexBuffers_)
    , transformations_(rhs.transformations_)
    , modelTransform_(rhs.modelTransform_)
    , worldTransform_(rhs.worldTransform_)
    , basis_(rhs.basis_)
    , offset_(rhs.offset_)
    , spaceTransforms_(rhs.spaceTransforms_)
    , meshProperties_(rhs.meshProperties_)
    , min_(rhs.min_)
    , max_(rhs.max_)
    , extent_(rhs.extent_)
    , dataBoundingBox_(rhs.dataBoundingBox_)
    , modelBoundingBox_(rhs.modelBoundingBox_)
    , worldBoundingBox_(rhs.worldBoundingBox_)
    , buffers_(rhs.buffers_)
    , indexBuffers_(rhs.indexBuffers_) {

    defaultMeshInfo_.addProperties(defaultDrawType_, defaultConnectivity_);
    transformations_.addProperties(modelTransform_, worldTransform_, basis_, offset_);
    meshProperties_.addProperties(min_, max_, extent_, dataBoundingBox_, modelBoundingBox_,
                                  worldBoundingBox_);
    addProperties(defaultMeshInfo_, numBuffers_, numIndexBuffers_, transformations_,
                  meshProperties_, buffers_, indexBuffers_);
    for (auto& transform : spaceTransforms_) {
        transformations_.addProperty(transform);
    }
}

MeshInformationProperty* MeshInformationProperty::clone() const {
    return new MeshInformationProperty(*this);
}

namespace {

template <typename T>
void allocateBufferProps(CompositeProperty* composite, const std::string& nameprefix,
                         size_t count) {
    while (composite->size() < count) {
        auto p = std::make_unique<T>(nameprefix + std::to_string(composite->size()), "");
        p->setReadOnly(true);
        composite->addProperty(p.release());
    }
    // remove superfluous child properties
    while (composite->size() > count) {
        composite->removeProperty(composite->size() - 1);
    }
}

}  // namespace

void MeshInformationProperty::updateForNewMesh(const Mesh& mesh) {
    const auto meshInfo = mesh.getDefaultMeshInfo();
    defaultDrawType_.set(fmt::to_string(meshInfo.dt));
    defaultConnectivity_.set(fmt::to_string(meshInfo.ct));

    const auto numBuffers = mesh.getNumberOfBuffers();

    numBuffers_.set(numBuffers);
    numIndexBuffers_.set(mesh.getNumberOfIndices());

    // transformations
    modelTransform_.set(mesh.getModelMatrix());
    worldTransform_.set(mesh.getWorldMatrix());
    basis_.set(mesh.getBasis());
    offset_.set(mesh.getOffset());

    const auto& trans = mesh.getCoordinateTransformer();
    for (auto&& [index, transform] : util::enumerate(spaceTransforms_)) {
        auto [from, to] = transforms[index];
        transform.set(trans.getMatrix(from, to));
    }

    // general mesh information
    if (meshProperties_.isChecked()) {
        auto [buffer, location] = mesh.findBuffer(BufferType::PositionAttrib);
        if (buffer) {
            auto [min, max] = util::bufferMinMax(buffer);
            min_.set(min);
            max_.set(max);
            extent_.set(max - min);

            auto bbox{glm::scale(dvec3{max} - dvec3{min})};
            bbox[3] = dvec4{dvec3{min}, 1.0};

            dataBoundingBox_.set(bbox);
            modelBoundingBox_.set(trans.getDataToModelMatrix() * bbox);
            worldBoundingBox_.set(trans.getDataToWorldMatrix() * bbox);
        } else {
            min_.resetToDefaultState();
            max_.resetToDefaultState();
            extent_.resetToDefaultState();
            dataBoundingBox_.resetToDefaultState();
            modelBoundingBox_.resetToDefaultState();
            worldBoundingBox_.resetToDefaultState();
        }
    }

    // update buffer information
    allocateBufferProps<MeshBufferInformationProperty>(&buffers_, "meshbuffer", numBuffers);
    const auto numIndexBuffers = std::min(mesh.getNumberOfIndices(), maxShownIndexBuffers_);
    allocateBufferProps<IndexBufferInformationProperty>(&indexBuffers_, "indexbuffer",
                                                        numIndexBuffers);

    const auto updateBufferProperty = [](auto* prop, const auto& elem, const std::string& name) {
        prop->setDisplayName(name);
        prop->updateFromBuffer(elem.first, *elem.second.get());
    };

    // update mesh buffer information
    const auto& bufferprops = buffers_.getProperties();
    const auto& buffers = mesh.getBuffers();
    for (size_t i = 0; i < numBuffers; ++i) {
        updateBufferProperty(static_cast<MeshBufferInformationProperty*>(bufferprops[i]),
                             buffers[i], fmt::format("Buffer {}", i + 1));
    }

    // update index buffer information
    const auto& indexbufferprops = indexBuffers_.getProperties();
    const auto& indices = mesh.getIndexBuffers();
    for (size_t i = 0; i < numIndexBuffers; ++i) {
        updateBufferProperty(static_cast<IndexBufferInformationProperty*>(indexbufferprops[i]),
                             indices[i], fmt::format("Index Buffer {}", i + 1));
    }

    util::for_each_in_tuple([](auto& e) { e.setCurrentStateAsDefault(); }, props());
}

}  // namespace inviwo
