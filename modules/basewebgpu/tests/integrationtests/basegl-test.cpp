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

#include <inviwo/basewebgpu/basewebgpumodulesharedlibrary.h>
#include <inviwo/webgpu/webgpumodule.h>
#include <inviwo/webgpu/webgpumodulesharedlibrary.h>
#include <inviwo/webgpu/webgpuruntime.h>
#include <modules/base/basemodulesharedlibrary.h>
#include <modules/base/processors/imagesource.h>
#include <modules/base/processors/imagelayoutbase.h>
#include <modules/base/processors/imageoverlaybase.h>
#include <modules/base/properties/splitterproperty.h>
#include <modules/basegl/baseglmodulesharedlibrary.h>
#include <modules/brushingandlinking/brushingandlinkingmodulesharedlibrary.h>
#include <modules/fontrendering/fontrenderingmodulesharedlibrary.h>
#include <modules/glfw/glfwmodulesharedlibrary.h>
#include <modules/opengl/openglmodulesharedlibrary.h>
#include <inviwo/core/common/coremodulesharedlibrary.h>
#include <inviwo/core/common/inviwoapplication.h>
#include <inviwo/core/common/inviwomodulefactoryobject.h>
#include <inviwo/core/datastructures/image/image.h>
#include <inviwo/core/datastructures/image/layer.h>
#include <inviwo/core/datastructures/image/layerram.h>
#include <inviwo/core/datastructures/volume/volume.h>
#include <inviwo/core/datastructures/volume/volumeram.h>
#include <inviwo/core/ports/volumeport.h>
#include <inviwo/core/ports/imageport.h>
#include <inviwo/core/interaction/events/resizeevent.h>
#include <inviwo/core/properties/boolcompositeproperty.h>
#include <inviwo/core/properties/boolproperty.h>
#include <inviwo/core/properties/compositeproperty.h>
#include <inviwo/core/properties/optionproperty.h>
#include <inviwo/core/properties/ordinalproperty.h>
#include <inviwo/core/properties/transferfunctionproperty.h>
#include <inviwo/core/processors/processor.h>
#include <inviwo/core/processors/processorfactory.h>
#include <inviwo/core/util/logcentral.h>

#include <warn/push>
#include <warn/ignore/all>
#include <gtest/gtest.h>
#include <warn/pop>

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <string_view>
#include <vector>

namespace inviwo {

namespace {

void compareSlices(InviwoApplication& app) {
    // A unit basis and square viewport keep the GL viewer's aspect correction
    // neutral. Distinct odd voxel counts avoid sampling a boundary in either API.
    constexpr size2_t viewport{19, 19};
    auto volume = std::make_shared<Volume>(size3_t{17, 9, 5}, DataUInt8::get());
    volume->setBasis(mat3{1.0f});
    volume->setInterpolation(InterpolationType::Nearest);
    auto* data = static_cast<uint8_t*>(volume->getEditableRepresentation<VolumeRAM>()->getData());
    for (size_t i = 0; i < 17 * 9 * 5; ++i) data[i] = static_cast<uint8_t>((i * 13) % 251);
    VolumeOutport source{"field"};
    source.setData(volume);
    source.setValid();
    auto gl = app.getProcessorFactory()->createShared("org.inviwo.VolumeSliceGL");
    auto gpu = app.getProcessorFactory()->createShared("org.inviwo.webgpu.VolumeSlice");
    ASSERT_TRUE(gl && gpu);
    for (auto* proc : {gl.get(), gpu.get()}) {
        proc->getInport("volume")->connectTo(&source);
        dynamic_cast<ImageOutport&>(*proc->getOutport("outport")).setDimensions(viewport);
        proc->initializeResources();
        proc->getProperty<IntProperty>("sliceX")->set(4);
        proc->getProperty<IntProperty>("sliceY")->set(6);
        proc->getProperty<IntProperty>("sliceZ")->set(2);
    }
    const auto render = [](Processor& proc, size_t turn, bool horizontal, bool vertical) {
        auto& transform = *proc.getProperty<CompositeProperty>("trafoGroup");
        transform.getProperty<OptionPropertyInt>("rotation")->setSelectedIndex(turn);
        transform.getProperty<BoolProperty>("flipHorizontal")->set(horizontal);
        transform.getProperty<BoolProperty>("flipVertical")->set(vertical);
        proc.process();
        return dynamic_cast<ImageOutport&>(*proc.getOutport("outport")).getData();
    };
    const auto compare = [&]() {
        for (size_t axis : {2, 1, 0}) {
            SCOPED_TRACE(axis);
            for (auto* proc : {gl.get(), gpu.get()}) {
                proc->getProperty<OptionPropertyInt>("sliceAxis")->setSelectedIndex(axis);
            }
            for (size_t turn = 0; turn < 4; ++turn) {
                SCOPED_TRACE(turn);
                const bool horizontal = turn & 1;
                const bool vertical = turn & 2;
                const auto ref = render(*gl, turn, horizontal, vertical);
                // GL rotates +Z to the negative slice normal. Its initial axes are
                // (Z,Y), (X,Z), (-X,Y) versus WebGPU's (Y,Z), (Z,X), (X,Y).
                const auto image =
                    render(*gpu, (turn + (axis == 2 ? 0 : 1)) % 4, !horizontal, vertical);
                ASSERT_EQ(ref->getDimensions(), viewport);
                ASSERT_EQ(image->getDimensions(), viewport);
                const auto* expected = ref->getColorLayer()->getRepresentation<LayerRAM>();
                const auto* actual = image->getColorLayer()->getRepresentation<LayerRAM>();
                for (size_t y = 0; y < viewport.y; ++y) {
                    for (size_t x = 0; x < viewport.x; ++x) {
                        const auto a = expected->getAsDVec4({x, y});
                        const auto b = actual->getAsDVec4({x, y});
                        for (int c = 0; c < 4; ++c) {
                            ASSERT_NEAR(a[c], b[c], 1.0) << x << "," << y << " component " << c;
                        }
                    }
                }
            }
        }
    };
    // The default BaseGL ramp is equivalent to WebGPU's grayscale mode.
    compare();
    SCOPED_TRACE("Transfer function and alpha offset");
    for (auto* proc : {gl.get(), gpu.get()}) {
        auto& group = *proc->getProperty<BoolCompositeProperty>("tfGroup");
        group.setChecked(true);
        group.getProperty<TransferFunctionProperty>("transferFunction")
            ->set(TransferFunction{{{.pos = 0.0, .color = {0, 0, 1, 0}},
                                    {.pos = 0.4, .color = {0, 1, 0.25f, 0.5f}},
                                    {.pos = 1.0, .color = {1, 0.25f, 0, 1}}}});
        group.getProperty<FloatProperty>("alphaOffset")->set(0.2f);
    }
    compare();
}

}  // namespace

TEST(BaseWebGPU, CompareProcessorsWithBaseGL) {
    LogCentral logger;
    LogCentral::init(&logger);
    InviwoApplication app{"Inviwo-BaseWebGPU-GL"};
    app.resizePool(0);
    std::vector<std::unique_ptr<InviwoModuleFactoryObject>> modules;
    modules.emplace_back(createInviwoCore());
    modules.emplace_back(createBaseModule());
    modules.emplace_back(createOpenGLModule());
    modules.emplace_back(createGLFWModule());
    modules.emplace_back(createBrushingAndLinkingModule());
    modules.emplace_back(createFontRenderingModule());
    modules.emplace_back(createBaseGLModule());
    modules.emplace_back(createWebGPUModule());
    modules.emplace_back(createBaseWebGPUModule());
    app.registerModules(std::move(modules));
    auto* module = dynamic_cast<WebGPUModule*>(app.getModuleByIdentifier("WebGPU"));
    ASSERT_NE(module, nullptr);
    const auto info = module->getRuntime().info();
    const auto* required = std::getenv("IVW_WEBGPU_REQUIRE_ADAPTER");
    if ((!required || std::string_view{required} != "1") &&
        (info.status == webgpu::Status::Unavailable || !app.getModuleByIdentifier("GLFW"))) {
        GTEST_SKIP() << "OpenGL and WebGPU adapters required";
    }
    ASSERT_NE(app.getModuleByIdentifier("GLFW"), nullptr);
    ASSERT_EQ(info.status, webgpu::Status::Ready) << info.message;

    compareSlices(app);

    constexpr size_t n = 17 * 9 * 5;
    auto vector = std::make_shared<Volume>(size3_t{17, 9, 5}, DataVec3Float32::get());
    auto scalar = std::make_shared<Volume>(size3_t{17, 9, 5}, DataFloat32::get());
    auto second = std::make_shared<Volume>(size3_t{17, 9, 5}, DataFloat32::get());
    auto* v = static_cast<vec3*>(vector->getEditableRepresentation<VolumeRAM>()->getData());
    auto* a = static_cast<float*>(scalar->getEditableRepresentation<VolumeRAM>()->getData());
    auto* b = static_cast<float*>(second->getEditableRepresentation<VolumeRAM>()->getData());
    for (size_t i = 0; i < n; ++i) {
        v[i] = i % 2 ? vec3{3, 4, 0} : vec3{0};
        a[i] = i % 2 ? 0.75f : 0.125f;
        b[i] = i % 3 ? 0.5f : 0.25f;
    }
    for (const auto* name : {"VectorMagnitude", "VolumeBinary", "VolumeDiff"}) {
        SCOPED_TRACE(name);
        VolumeOutport source{"field"}, other{"second"};
        source.setData(std::string_view{name} == "VectorMagnitude" ? vector : scalar);
        other.setData(second);
        auto evaluate = [&](std::string prefix) {
            auto processor = app.getProcessorFactory()->createShared(prefix + name);
            if (!processor)
                throw Exception(SourceContext{}, "Missing processor {}{}", prefix, name);
            processor->getInport("inputVolume")->connectTo(&source);
            if (auto* port = processor->getInport("volume2")) port->connectTo(&other);
            processor->initializeResources();
            processor->process();
            auto result =
                dynamic_cast<VolumeOutport&>(*processor->getOutport("outputVolume")).getData();
            processor->getInport("inputVolume")->disconnectFrom(&source);
            if (auto* port = processor->getInport("volume2")) port->disconnectFrom(&other);
            return result;
        };
        auto gl = evaluate("org.inviwo.");
        auto gpu = evaluate("org.inviwo.webgpu.");
        ASSERT_EQ(gpu->getDataFormat(), gl->getDataFormat());
        EXPECT_EQ(gpu->getDimensions(), gl->getDimensions());
        EXPECT_EQ(gpu->dataMap.dataRange, gl->dataMap.dataRange);
        const auto* expected = gl->getRepresentation<VolumeRAM>()->getData();
        const auto* actual = gpu->getRepresentation<VolumeRAM>()->getData();
        if (gl->getDataFormat() == DataUInt8::get()) {
            EXPECT_EQ(std::memcmp(expected, actual, n), 0);
        } else {
            for (size_t i = 0; i < n; ++i) {
                ASSERT_NEAR(static_cast<const float*>(expected)[i],
                            static_cast<const float*>(actual)[i], 1e-5f)
                    << i;
            }
        }
    }
    constexpr size2_t dims{17, 9};
    auto image = std::make_shared<Image>(dims);
    auto* pixels = static_cast<glm::u8vec4*>(
        image->getColorLayer()->getEditableRepresentation<LayerRAM>()->getData());
    auto* depth = static_cast<float*>(
        image->getDepthLayer()->getEditableRepresentation<LayerRAM>()->getData());
    auto* ids = static_cast<glm::u8vec4*>(
        image->getPickingLayer()->getEditableRepresentation<LayerRAM>()->getData());
    for (size_t i = 0; i < dims.x * dims.y; ++i) {
        pixels[i] = glm::u8vec4{(i * 5) % 256, (i * 7) % 256, (i * 9) % 256, (i * 3) % 256};
        depth[i] = static_cast<float>(i + 1) / 256;
        ids[i] = glm::u8vec4{i, 5, 9, 255};
    }
    // Disconnecting an image port propagates a resize event through its owning processor.
    ImageSource owner{&app};
    auto& imageSource = dynamic_cast<ImageOutport&>(*owner.getOutport("image"));
    imageSource.setData(image);
    imageSource.setValid();
    ImageSource other{&app};
    auto& secondImage = dynamic_cast<ImageOutport&>(*other.getOutport("image"));
    auto right = std::make_shared<Image>(dims);
    auto* data = static_cast<glm::u8vec4*>(
        right->getColorLayer()->getEditableRepresentation<LayerRAM>()->getData());
    std::fill_n(data, dims.x * dims.y, glm::u8vec4{6, 12, 72, 128});
    auto* rightDepth = static_cast<float*>(
        right->getDepthLayer()->getEditableRepresentation<LayerRAM>()->getData());
    auto* rightIds = static_cast<glm::u8vec4*>(
        right->getPickingLayer()->getEditableRepresentation<LayerRAM>()->getData());
    std::fill_n(rightDepth, dims.x * dims.y, 0.75f);
    std::fill_n(rightIds, dims.x * dims.y, glm::u8vec4{6, 9, 20, 255});
    secondImage.setData(right);
    secondImage.setValid();
    for (const std::string_view testCase : {"ImageInvert",
                                            "ImageGrayscale",
                                            "ImageGamma",
                                            "ImageBinary",
                                            "ImageGradient",
                                            "Jacobian2D",
                                            "FindEdges",
                                            "ImageHighPass",
                                            "ImageLowPass",
                                            "ImageNormalization",
                                            "ImageResample",
                                            "ImageResampleBicubic",
                                            "ImageScaling",
                                            "ImageLayout",
                                            "ImageSubset",
                                            "SplitImage",
                                            "SplitImageHorizontal",
                                            "ImageOverlay",
                                            "ImageOverlayReplace",
                                            "RowLayout",
                                            "ColumnLayout",
                                            "GridLayout"}) {
        SCOPED_TRACE(testCase);
        const auto resampling = testCase.starts_with("ImageResample");
        const auto scaling = testCase == "ImageScaling";
        const auto layout = testCase == "ImageLayout";
        const auto cells =
            testCase == "RowLayout" || testCase == "ColumnLayout" || testCase == "GridLayout";
        const auto subset = testCase == "ImageSubset";
        const auto split = testCase.starts_with("SplitImage");
        const auto overlay = testCase.starts_with("ImageOverlay");
        const auto resizeOutput = layout || cells || scaling || split || overlay;
        const auto size = resampling                          ? size2_t{35, 33}
                          : scaling                           ? dims * size_t{2}
                          : layout || testCase == "RowLayout" ? size2_t{34, 9}
                          : testCase == "ColumnLayout"        ? size2_t{17, 18}
                          : testCase == "GridLayout"          ? size2_t{34, 18}
                          : subset                            ? size2_t{11, 5}
                                                              : dims;
        const auto evaluate = [&](std::string prefix) {
            std::string name{testCase};
            if (resampling) name = "ImageResample";
            if (split) name = "SplitImage";
            if (overlay) name = "ImageOverlay";
            if ((layout || subset || overlay) && prefix == "org.inviwo.") name += "GL";
            auto proc = app.getProcessorFactory()->createShared(prefix + name);
            if (!proc) throw Exception(SourceContext{}, "Missing processor {}{}", prefix, name);
            auto* in = proc->getInport(layout         ? "multiinport"
                                       : split        ? "inputA"
                                       : resizeOutput ? "inport"
                                                      : "inputImage");
            auto& out = dynamic_cast<ImageOutport&>(
                *proc->getOutport(resizeOutput ? "outport" : "outputImage"));
            in->connectTo(&imageSource);
            Inport* extra = nullptr;
            if (layout || cells || split || overlay) {
                extra = layout || cells ? in : proc->getInport(split ? "inputB" : "overlay");
                extra->connectTo(&secondImage);
            }
            if (cells) proc->getProperty<SplitterProperty>("splitterSettings")->setChecked(false);
            if (name == "ImageGamma") proc->getProperty<FloatProperty>("gammaFactor")->set(1.7f);
            if (subset) {
                proc->getProperty<IntSizeTMinMaxProperty>("rangeX")->set({3, 14}, {0, 17}, 1, 1);
                proc->getProperty<IntSizeTMinMaxProperty>("rangeY")->set({2, 7}, {0, 9}, 1, 1);
            }
            if (resampling) {
                proc->getProperty<OptionPropertyInt>("outputSizeMode")
                    ->setSelectedIdentifier("custom");
                proc->getProperty<IntVec2Property>("targetResolution")->set(ivec2{size});
                proc->getProperty<OptionPropertyInt>("interpolationType")
                    ->setSelectedIndex(testCase == "ImageResampleBicubic" ? 1 : 0);
            }
            if (scaling)
                proc->getProperty<OptionPropertyDouble>("scalingFactor")
                    ->setSelectedIdentifier("two");
            if (layout) {
                proc->getProperty<OptionProperty<ImageLayoutBase::Layout>>("layout")
                    ->setSelectedIdentifier("verticalSplit");
            }
            if (split) {
                proc->getProperty<SplitterProperty>("handlebarWidget")->setChecked(false);
                proc->getProperty<FloatProperty>("splitPosition")->set(0.375f);
                proc->getProperty<OptionProperty<splitter::Direction>>("splitDirection")
                    ->setSelectedIndex(testCase == "SplitImage" ? 0 : 1);
            }
            if (overlay) {
                // Offset a full-size overlay beyond the right and bottom edges.
                proc->getProperty<BoolCompositeProperty>("border")->setChecked(false);
                auto& view = *proc->getProperty<ImageOverlayProperty>("overlay");
                view.getProperty<FloatVec2Property>("position")->set(vec2{0.75f});
                view.getProperty<FloatVec2Property>("size")->set(vec2{1.0f});
                if (testCase == "ImageOverlayReplace") {
                    view.getProperty<OptionProperty<ImageOverlayProperty::BlendMode>>("blendMode")
                        ->setSelectedIdentifier("replace");
                }
            }
            ImageInport sink{"sink"};
            if (resizeOutput) {
                ResizeEvent resize{size};
                out.propagateEvent(&resize, &sink);
            }
            proc->initializeResources();
            proc->process();
            const auto result = out.getData();
            in->disconnectFrom(&imageSource);
            if (extra) extra->disconnectFrom(&secondImage);
            return result;
        };
        auto ref = evaluate("org.inviwo.");
        auto test = evaluate("org.inviwo.webgpu.");
        ASSERT_EQ(ref->getDataFormat(), test->getDataFormat());
        ASSERT_EQ(ref->getDimensions(), size);
        ASSERT_EQ(test->getDimensions(), size);
        if (layout || cells || subset || split || overlay) {
            const auto* glIds = ref->getPickingLayer()->getRepresentation<LayerRAM>();
            const auto* gpuIds = test->getPickingLayer()->getRepresentation<LayerRAM>();
            const auto* glDepth = ref->getDepthLayer()->getRepresentation<LayerRAM>();
            const auto* gpuDepth = test->getDepthLayer()->getRepresentation<LayerRAM>();
            for (size_t y = 0; y < size.y; ++y) {
                for (size_t x = 0; x < size.x; ++x) {
                    ASSERT_EQ(glIds->getAsDVec4({x, y}), gpuIds->getAsDVec4({x, y}));
                    ASSERT_NEAR(glDepth->getAsDouble({x, y}), gpuDepth->getAsDouble({x, y}), 1e-6)
                        << x << "," << y;
                }
            }
        }
        const auto* gl = ref->getColorLayer()->getRepresentation<LayerRAM>();
        const auto* gpu = test->getColorLayer()->getRepresentation<LayerRAM>();
        const bool exact = testCase == "ImageBinary" || layout || cells || subset || split ||
                           testCase == "ImageOverlayReplace";
        const auto tolerance = ref->getDataFormat()->getNumericType() == NumericType::Float
                                   ? 1e-5
                                   : (exact ? 0.0 : 1.0);
        for (size_t y = 0; y < size.y; ++y) {
            for (size_t x = 0; x < size.x; ++x) {
                const auto expected = gl->getAsDVec4({x, y});
                const auto actual = gpu->getAsDVec4({x, y});
                for (size_t c = 0; c < ref->getDataFormat()->getComponents(); ++c) {
                    ASSERT_NEAR(actual[c], expected[c], tolerance)
                        << x << "," << y << " component " << c;
                }
            }
        }
    }
    // At a half-pixel boundary GL preserves both original upstream sizes.
    // WebGPU partitions the available pixels so its last scissor stays in bounds.
    imageSource.setHandleResizeEvents(true);
    secondImage.setHandleResizeEvents(true);
    for (const bool gpu : {false, true}) {
        auto row = app.getProcessorFactory()->createShared(gpu ? "org.inviwo.webgpu.RowLayout"
                                                               : "org.inviwo.RowLayout");
        ASSERT_TRUE(row);
        auto* in = row->getInport("inport");
        in->connectTo(&imageSource);
        in->connectTo(&secondImage);
        ImageInport sink{"sink"};
        ResizeEvent resize{{35, 9}};
        row->getOutport("outport")->propagateEvent(&resize, &sink);
        EXPECT_EQ(imageSource.getDimensions(), size2_t(18, 9));
        EXPECT_EQ(secondImage.getDimensions(), size2_t(gpu ? 17 : 18, 9));
        in->disconnectFrom(&imageSource);
        in->disconnectFrom(&secondImage);
    }
}

}  // namespace inviwo
