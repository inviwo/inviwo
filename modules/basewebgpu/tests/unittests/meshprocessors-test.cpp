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

#include "webgpufixture.h"

#include <inviwo/basewebgpu/processors/meshprocessors.h>
#include <inviwo/webgpu/geometry/meshwebgpu.h>
#include <inviwo/webgpu/image/imagewebgpu.h>
#include <inviwo/core/datastructures/buffer/buffer.h>
#include <inviwo/core/datastructures/buffer/bufferram.h>
#include <inviwo/core/datastructures/image/image.h>
#include <inviwo/core/datastructures/image/layerram.h>
#include <inviwo/core/datastructures/volume/volume.h>
#include <inviwo/core/datastructures/volume/volumeram.h>
#include <modules/base/algorithm/cubeproxygeometry.h>
#include <inviwo/core/interaction/events/mouseevent.h>
#include <inviwo/core/interaction/events/pickingevent.h>
#include <inviwo/core/interaction/pickingmanager.h>
#include <inviwo/core/interaction/pickingaction.h>

namespace inviwo::webgpu {

namespace {

using WebGPUMesh = WebGPUFixture;

ImageOutport& output(Processor& proc, std::string_view name) {
    auto& port = dynamic_cast<ImageOutport&>(*proc.getOutport(name));
    port.setDimensions({64, 64});
    return port;
}

TEST_F(WebGPUMesh, OrthographicPickingAndIndexEdits) {
    auto mesh = std::make_shared<Mesh>(DrawType::Triangles, ConnectivityType::None);
    mesh->addBuffer(BufferType::PositionAttrib,
                    util::makeBuffer<vec2>({{0, 0}, {1, 0}, {1, 1}, {0, 1}}));
    mesh->addBuffer(BufferType::ColorAttrib,
                    util::makeBuffer<vec4>(std::vector<vec4>(4, vec4{1, 0, 0, 1})));
    constexpr uint32_t id = 0xabcdef;
    mesh->addBuffer(BufferType::PickingAttrib,
                    util::makeBuffer<uint32_t>(std::vector<uint32_t>(4, id)));
    mesh->addIndices(mesh->getDefaultMeshInfo(), util::makeIndexBuffer({0, 1, 2}));
    mesh->addIndices(mesh->getDefaultMeshInfo(), util::makeIndexBuffer({0, 2, 3}));
    MeshOutport source{"source"};
    source.setData(mesh);
    source.setValid();
    Mesh2DRenderProcessor render{app.get()};
    render.getInport("inputMesh")->connectTo(&source);
    auto& port = output(render, "outputImage");
    render.process();
    const auto* group = mesh->getRepresentation<MeshWebGPU>();
    ASSERT_TRUE(group->isValid());
    EXPECT_EQ(group->vertices().size(), 3);
    EXPECT_EQ(group->indices().size(), 2);
    for (const auto point : {size2_t{2, 62}, size2_t{62, 2}}) {
        EXPECT_EQ(port.getData()->readPixel(point, LayerType::Color), dvec4(255, 0, 0, 255));
        EXPECT_NEAR(port.getData()->readPixel(point, LayerType::Depth).x, 0.5, 1e-6);
        const auto color = port.getData()->readPixel(point, LayerType::Picking);
        EXPECT_EQ(uvec3{color}, PickingManager::indexToColor(id));
        EXPECT_EQ(color.a, 255);
    }
    const auto stats = runtime->transferStats();
    EXPECT_EQ(stats.uploads, 5);
    EXPECT_EQ(stats.downloads, 0);
    EXPECT_EQ(stats.renderPipelines, 1);
    auto* data = mesh->getIndices(1)->getEditableRAMRepresentation();
    data->getDataContainer()[2] = 2;
    EXPECT_FALSE(group->isValid());
    render.process();
    EXPECT_TRUE(group->isValid());
    EXPECT_EQ(runtime->transferStats().uploads, stats.uploads + 1);
    EXPECT_EQ(runtime->transferStats().renderPipelines, stats.renderPipelines);
    EXPECT_EQ(port.getData()->readPixel({2, 62}, LayerType::Color), dvec4(0));
    EXPECT_EQ(port.getData()->readPixel({62, 2}, LayerType::Color), dvec4(255, 0, 0, 255));
    auto clone = std::unique_ptr<Mesh>{mesh->clone()};
    EXPECT_TRUE(clone->getRepresentation<MeshWebGPU>()->isValid());
    EXPECT_NE(group->find(BufferType::PositionAttrib),
              clone->getRepresentation<MeshWebGPU>()->find(BufferType::PositionAttrib));
}

std::shared_ptr<Mesh> triangle(float z) {
    auto mesh = std::make_shared<Mesh>(DrawType::Triangles, ConnectivityType::None);
    mesh->addBuffer(BufferType::PositionAttrib,
                    util::makeBuffer<vec3>({{-1, -1, z}, {1, -1, z}, {0, 1, z}}));
    return mesh;
}

void camera(Processor& proc) {
    auto* cam = proc.getProperty<CameraProperty>("camera");
    cam->setLook({0, 0, 3}, {0, 0, 0}, {0, 1, 0});
    cam->setAspectRatio(1);
}

TEST_F(WebGPUMesh, UnindexedDepthAndBackground) {
    MeshOutport nearPort{"nearPort"};
    nearPort.setData(triangle(0.5f));
    nearPort.setValid();
    MeshRenderProcessor first{app.get()};
    first.getInport("geometry")->connectTo(&nearPort);
    auto& foreground = output(first, "image");
    camera(first);
    first.process();
    foreground.setValid();
    const auto center = size2_t{32};
    const auto depth = foreground.getData()->readPixel(center, LayerType::Depth).x;
    EXPECT_LT(depth, 1.0);
    EXPECT_EQ(foreground.getData()->readPixel(center, LayerType::Color), dvec4(191, 191, 191, 255));
    EXPECT_EQ(foreground.getData()->readPixel(center, LayerType::Picking), dvec4(0));
    auto back = triangle(-0.2f);
    back->addBuffer(BufferType::ColorAttrib,
                    util::makeBuffer<vec4>(std::vector<vec4>(3, vec4{0, 0, 1, 1})));
    MeshOutport farPort{"farPort"};
    farPort.setData(back);
    farPort.setValid();
    MeshRenderProcessor second{app.get()};
    second.getInport("geometry")->connectTo(&farPort);
    second.getInport("imageInport")->connectTo(&foreground);
    auto& composite = output(second, "image");
    camera(second);
    second.process();
    EXPECT_EQ(composite.getData()->readPixel(center, LayerType::Color), dvec4(191, 191, 191, 255));
    EXPECT_EQ(composite.getData()->readPixel(center, LayerType::Depth).x, depth);
    second.getProperty<CompositeProperty>("geometry")
        ->getProperty<BoolProperty>("enableDepthTest_")
        ->set(false);
    second.process();
    EXPECT_EQ(composite.getData()->readPixel(center, LayerType::Color), dvec4(0, 0, 255, 255));
    EXPECT_EQ(composite.getData()->readPixel(center, LayerType::Depth).x, depth);
    EXPECT_EQ(runtime->transferStats().downloads, 0);
}

TEST_F(WebGPUMesh, PickingHoverDragAndWinding) {
    MeshOutport source{"source"};
    auto mesh = triangle(0);
    source.setData(mesh);
    source.setValid();
    MeshPicking picker{app.get()};
    picker.getInport("geometryInport")->connectTo(&source);
    auto& port = output(picker, "outport");
    camera(picker);
    picker.process();
    const auto color = port.getData()->readPixel({32, 32}, LayerType::Picking);
    const auto id = PickingManager::colorToIndex(uvec3{color});
    ASSERT_NE(id, 0);
    const auto* action = PickingManager::getPtr()->getPickingActionFromIndex(id);
    ASSERT_NE(action, nullptr);
    const auto depth = port.getData()->readPixel({32, 32}, LayerType::Depth).x * 2.0 - 1.0;
    MouseEvent move{MouseButton::Left,
                    MouseState::Move,
                    MouseButtons{MouseButton::Left},
                    KeyModifiers{flags::empty},
                    {0.6, 0.5},
                    {64, 64},
                    depth};
    const auto send = [&](PickingState state) {
        PickingEvent event{action,
                           &move,
                           state,
                           PickingPressState::Move,
                           PickingPressItem::Primary,
                           PickingHoverState::Move,
                           PickingPressItem::Primary,
                           id,
                           id,
                           id,
                           id,
                           {0, 0, depth},
                           {0, 0, depth}};
        (*action)(&event);
    };
    send(PickingState::Started);
    picker.process();
    EXPECT_EQ(port.getData()->readPixel({32, 32}, LayerType::Color), dvec4(255, 0, 0, 255));
    send(PickingState::Updated);
    auto* pos = picker.getProperty<FloatVec3Property>("position");
    EXPECT_GT(pos->get().x, 0);
    pos->set(vec3{0});
    send(PickingState::Finished);
    auto model = mat4{1};
    model[0][0] = -1;
    mesh->setModelMatrix(model);
    picker.process();
    EXPECT_EQ(port.getData()->readPixel({32, 32}, LayerType::Picking), dvec4(0));
    picker.getProperty<OptionPropertyInt>("cullFace")->setSelectedIndex(1);
    picker.process();
    EXPECT_EQ(port.getData()->readPixel({32, 32}, LayerType::Picking), color);
    EXPECT_EQ(runtime->transferStats().downloads, 0);
}

TEST_F(WebGPUMesh, ProxyAndAnalyticRaycasters) {
    auto field = std::make_shared<Volume>(size3_t{15, 13, 9}, DataFloat32::get());
    field->dataMap.dataRange = {0, 1};
    auto* data = static_cast<float*>(field->getEditableRepresentation<VolumeRAM>()->getData());
    for (size_t i = 0; i < 15 * 13 * 9; ++i) {
        data[i] = 0.1f + 0.8f * static_cast<float>(i % 15) / 14.0f;
    }
    VolumeOutport source{"field"};
    MeshOutport proxy{"proxy"};
    EntryExitPoints points{app.get()};
    points.getInport("geometry")->connectTo(&proxy);
    auto& entry = output(points, "entry");
    auto& exit = output(points, "exit");
    VolumeRaycaster standard{app.get()};
    standard.getInport("entry")->connectTo(&entry);
    standard.getInport("exit")->connectTo(&exit);
    AnalyticVolumeRaycaster analytic{app.get()};
    auto& a = output(analytic, "outport");
    auto& b = output(standard, "outport");
    for (auto* ray : std::array<Processor*, 2>{&analytic, &standard}) {
        ray->getInport("volume")->connectTo(&source);
        ray->getProperty<TransferFunctionProperty>("transferFunction")
            ->set(TransferFunction{
                {{.pos = 0.0, .color = {1, 0, 0, 0.2f}}, {.pos = 1.0, .color = {0, 0, 1, 0.8f}}}});
    }
    for (const bool mirrored : {false, true}) {
        mat3 basis{2.0f};
        basis[0].x = mirrored ? -1.5f : 1.5f;
        basis[1].y = 1.25f;
        field->setBasis(basis);
        field->setOffset(-0.5f * basis * vec3{1});
        source.setData(field);
        source.setValid();
        proxy.setData(algorithm::createCubeProxyGeometry(field, meshutil::IncludeNormals::No));
        proxy.setValid();
        for (const bool clipped : {false, true}) {
            for (auto* proc : std::array<Processor*, 3>{&points, &standard, &analytic}) {
                camera(*proc);
                proc->getProperty<CameraProperty>("camera")->setNearPlaneDist(clipped ? 2.5 : 0.1);
            }
            const auto stats = runtime->transferStats();
            points.process();
            entry.setValid();
            exit.setValid();
            const auto first = entry.getData()->readPixel({32, 32}, LayerType::Color);
            const auto last = exit.getData()->readPixel({32, 32}, LayerType::Color);
            EXPECT_EQ(first.a, 1.0);
            EXPECT_EQ(last.a, 1.0);
            EXPECT_NEAR(first.z, clipped ? 0.75 : 1, 1e-5);
            EXPECT_NEAR(last.z, 0, 1e-5);
            if (clipped) EXPECT_EQ(entry.getData()->readPixel({32, 32}, LayerType::Depth).x, 0.0);
            standard.process();
            analytic.process();
            EXPECT_EQ(runtime->transferStats().downloads, stats.downloads);
            // Mirroring swaps front and back culling in the two depth pipelines.
            EXPECT_EQ(runtime->transferStats().renderPipelines, mirrored ? 7 : 5);
            if (clipped) EXPECT_EQ(runtime->transferStats().renderPipelines, stats.renderPipelines);
            for (const auto type : {LayerType::Color, LayerType::Depth}) {
                const auto* ref = a.getData()->getLayer(type)->getRepresentation<LayerRAM>();
                const auto* test = b.getData()->getLayer(type)->getRepresentation<LayerRAM>();
                double maxDiff = 0.0;
                size2_t pos{0};
                for (size_t y = 0; y < 64; ++y) {
                    for (size_t x = 0; x < 64; ++x) {
                        auto d = glm::abs(ref->getAsDVec4({x, y}) - test->getAsDVec4({x, y}));
                        if (std::max({d.x, d.y, d.z, d.w}) > maxDiff) pos = {x, y};
                        maxDiff = std::max({maxDiff, d.x, d.y, d.z, d.w});
                    }
                }
                // At the cut edges the proxy interpolates rasterized endpoints,
                // while the analytic shader intersects the plane per pixel.
                const double depthTolerance = clipped ? 3e-5 : 1e-5;
                EXPECT_LE(maxDiff, type == LayerType::Depth ? depthTolerance : 1.0)
                    << "mirrored=" << mirrored << ", clipped=" << clipped << " at " << pos.x << ","
                    << pos.y << " expected " << ref->getAsDVec4(pos).x << " have "
                    << test->getAsDVec4(pos).x;
            }
        }
    }
    points.getProperty<BoolProperty>("capNearClipping")->set(false);
    points.process();
    EXPECT_EQ(entry.getData()->readPixel({32, 32}, LayerType::Color).a, 0.0);
}

}  // namespace
}  // namespace inviwo::webgpu
