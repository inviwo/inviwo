/*********************************************************************************
 *
 * Inviwo - Interactive Visualization Workshop
 *
 * Copyright (c) 2013-2026 Inviwo Foundation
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

#include <modules/basegl/baseglmodule.h>

#include <inviwo/core/common/inviwomodule.h>
#include <inviwo/core/common/modulepath.h>
#include <inviwo/core/io/serialization/ticpp.h>
#include <inviwo/core/io/serialization/versionconverter.h>
#include <inviwo/core/rendering/datavisualizer.h>
#include <inviwo/core/datastructures/geometry/mesh.h>
#include <inviwo/core/datastructures/image/layer.h>
#include <inviwo/core/datastructures/volume/volume.h>
#include <modules/basegl/datavisualizer/imagebackgroundvisualizer.h>
#include <modules/basegl/datavisualizer/imagevisualizer.h>
#include <modules/basegl/datavisualizer/layervisualizer.h>
#include <modules/basegl/datavisualizer/meshvisualizer.h>
#include <modules/basegl/datavisualizer/volumeraycastvisualizer.h>
#include <modules/basegl/datavisualizer/volumeslicevisualizer.h>
#include <modules/basegl/processors/axisalignedcutplane.h>
#include <modules/basegl/processors/background.h>
#include <modules/basegl/processors/cuberenderer.h>
#include <modules/basegl/processors/drawlines.h>
#include <modules/basegl/processors/drawpoints.h>
#include <modules/basegl/processors/embeddedvolumeslice.h>
#include <modules/basegl/processors/entryexitpointsprocessor.h>
#include <modules/basegl/processors/firstivwprocessor.h>
#include <modules/basegl/processors/geometryentryexitpoints.h>
#include <modules/basegl/processors/gizmorenderer.h>
#include <modules/basegl/processors/heightfieldprocessor.h>
#include <modules/basegl/processors/imageprocessing/columnrowlayout.h>
#include <modules/basegl/processors/imageprocessing/findedges.h>
#include <modules/basegl/processors/imageprocessing/imagebinary.h>
#include <modules/basegl/processors/imageprocessing/imagechannelcombine.h>
#include <modules/basegl/processors/imageprocessing/imagechannelselect.h>
#include <modules/basegl/processors/imageprocessing/imagecompositeprocessorgl.h>
#include <modules/basegl/processors/imageprocessing/imagegamma.h>
#include <modules/basegl/processors/imageprocessing/imagegradient.h>
#include <modules/basegl/processors/imageprocessing/imagegrayscale.h>
#include <modules/basegl/processors/imageprocessing/imagehighpass.h>
#include <modules/basegl/processors/imageprocessing/imageinvert.h>
#include <modules/basegl/processors/imageprocessing/imagelayer.h>
#include <modules/basegl/processors/imageprocessing/imagelayoutgl.h>
#include <modules/basegl/processors/imageprocessing/imagelowpass.h>
#include <modules/basegl/processors/imageprocessing/imagecolormapping.h>
#include <modules/basegl/processors/imageprocessing/imagemixer.h>
#include <modules/basegl/processors/imageprocessing/imagenormalizationprocessor.h>
#include <modules/basegl/processors/imageprocessing/imageoverlaygl.h>
#include <modules/basegl/processors/imageprocessing/imageresample.h>
#include <modules/basegl/processors/imageprocessing/imagescaling.h>
#include <modules/basegl/processors/imageprocessing/imagesubsetgl.h>
#include <modules/basegl/processors/imageprocessing/jacobian2d.h>
#include <modules/basegl/processors/imageprocessing/imagelayout3d.h>
#include <modules/basegl/processors/imageprocessing/layershader.h>
#include <modules/basegl/processors/instancerenderer.h>
#include <modules/basegl/processors/isoraycaster.h>
#include <modules/basegl/processors/layerprocessing/layerbinary.h>
#include <modules/basegl/processors/layerprocessing/layergradient.h>
#include <modules/basegl/processors/layerprocessing/layergrayscale.h>
#include <modules/basegl/processors/layerprocessing/layerinvert.h>
#include <modules/basegl/processors/layerprocessing/layercolormapping.h>
#include <modules/basegl/processors/layerprocessing/layernormalization.h>
#include <modules/basegl/processors/layerrenderer.h>
#include <modules/basegl/processors/lightingraycaster.h>
#include <modules/basegl/processors/lightscatteringvolumegl.h>
#include <modules/basegl/processors/lightvolumegl.h>
#include <modules/basegl/processors/lightvolumeraycaster.h>
#include <modules/basegl/processors/linerendererprocessor.h>
#include <modules/basegl/processors/mesh2drenderprocessorgl.h>
#include <modules/basegl/processors/meshpicking.h>
#include <modules/basegl/processors/meshrenderprocessorgl.h>
#include <modules/basegl/processors/multichannelraycaster.h>
#include <modules/basegl/processors/planegizmo.h>
#include <modules/basegl/processors/pointrenderer.h>
#include <modules/basegl/processors/raycasting/acceleratedvolumeraycaster.h>
#include <modules/basegl/processors/raycasting/analyticvolumeraycaster.h>
#include <modules/basegl/processors/raycasting/atlasvolumeraycaster.h>
#include <modules/basegl/processors/raycasting/multichannelvolumeraycaster.h>
#include <modules/basegl/processors/raycasting/sphericalvolumeraycaster.h>
#include <modules/basegl/processors/raycasting/standardvolumeraycaster.h>
#include <modules/basegl/processors/raycasting/temporalvolumeraycaster.h>
#include <modules/basegl/processors/raycasting/texturedisosurfacerenderer.h>
#include <modules/basegl/processors/raycasting/texturedvolumeraycaster.h>
#include <modules/basegl/processors/redgreenprocessor.h>
#include <modules/basegl/processors/ribbonrenderer.h>
#include <modules/basegl/processors/sphererenderer.h>
#include <modules/basegl/processors/splitimage.h>
#include <modules/basegl/processors/tuberendering.h>
#include <modules/basegl/processors/transformgizmo.h>
#include <modules/basegl/processors/volumemasker.h>
#include <modules/basegl/processors/volumeprocessing/vectormagnitudeprocessor.h>
#include <modules/basegl/processors/volumeprocessing/volume2dmapping.h>
#include <modules/basegl/processors/volumeprocessing/volumebinary.h>
#include <modules/basegl/processors/volumeprocessing/volumecombiner.h>
#include <modules/basegl/processors/volumeprocessing/volumediff.h>
#include <modules/basegl/processors/volumeprocessing/volumegradientmagnitude.h>
#include <modules/basegl/processors/volumeprocessing/volumegradientprocessor.h>
#include <modules/basegl/processors/volumeprocessing/volumelowpass.h>
#include <modules/basegl/processors/volumeprocessing/volumemapping.h>
#include <modules/basegl/processors/volumeprocessing/volumemask.h>
#include <modules/basegl/processors/volumeprocessing/volumemerger.h>
#include <modules/basegl/processors/volumeprocessing/volumenormalizationprocessor.h>
#include <modules/basegl/processors/volumeprocessing/volumeregionshrink.h>
#include <modules/basegl/processors/volumeprocessing/volumeshader.h>
#include <modules/basegl/processors/volumeraycaster.h>
#include <modules/basegl/processors/volumeslicegl.h>
#include <modules/basegl/properties/gizmoproperty.h>
#include <modules/basegl/properties/linesettingsproperty.h>
#include <modules/basegl/properties/splitterproperty.h>
// Autogenerated
#include <modules/basegl/shader_resources.h>
#include <modules/opengl/shader/shadermanager.h>

#include <string>
#include <utility>
#include <vector>

namespace inviwo {
class InviwoApplication;

using TransformGizmoLayer = TransformGizmo<Layer>;
using TransformGizmoMesh = TransformGizmo<Mesh>;
using TransformGizmoVolume = TransformGizmo<Volume>;

BaseGLModule::BaseGLModule(InviwoApplication* app) : InviwoModule(app, "BaseGL") {

    basegl::addShaderResources(ShaderManager::getPtr(), {getPath(ModulePath::GLSL)});

    registerProperty<LineSettingsProperty>();
    registerProperty<SplitterProperty>();
    registerProperty<GizmoProperty>();

    registerProcessor<AcceleratedVolumeRaycaster>();
    registerProcessor<AnalyticVolumeRaycaster>();
    registerProcessor<AtlasVolumeRaycaster>();
    registerProcessor<AxisAlignedCutPlane>();
    registerProcessor<Background>();
    registerProcessor<CubeRenderer>();
    registerProcessor<TexturedVolumeRaycaster>();
    registerProcessor<DrawLines>();
    registerProcessor<DrawPoints>();
    registerProcessor<EmbeddedVolumeSlice>();
    registerProcessor<EntryExitPoints>();
    registerProcessor<FirstIvwProcessor>();
    registerProcessor<GeometryEntryExitPoints>();
    registerProcessor<GizmoRenderer>();
    registerProcessor<HeightFieldProcessor>();
    registerProcessor<ISORaycaster>();
    registerProcessor<LightingRaycaster>();
    registerProcessor<LightScatteringVolumeGL>();
    registerProcessor<LightVolumeGL>();
    registerProcessor<LineRendererProcessor>();
    registerProcessor<Mesh2DRenderProcessorGL>();
    registerProcessor<MeshPicking>();
    registerProcessor<MeshRenderProcessorGL>();
    registerProcessor<MultiChannelVolumeRaycaster>();
    registerProcessor<MultichannelRaycaster>();
    registerProcessor<InstanceRenderer>();
    registerProcessor<PlaneGizmo>();
    registerProcessor<PointRenderer>();
    registerProcessor<RedGreenProcessor>();
    registerProcessor<SphereRenderer>();
    registerProcessor<SphericalVolumeRaycaster>();
    registerProcessor<SplitImage>();
    registerProcessor<StandardVolumeRaycaster>();
    registerProcessor<TemporalVolumeRaycaster>();
    registerProcessor<TransformGizmoLayer>();
    registerProcessor<TransformGizmoMesh>();
    registerProcessor<TransformGizmoVolume>();
    registerProcessor<TubeRendering>();
    registerProcessor<VolumeRaycaster>();
    registerProcessor<VolumeSliceGL>();

    // image processing
    registerProcessor<ColumnLayout>();
    registerProcessor<FindEdges>();
    registerProcessor<ImageBinary>();
    registerProcessor<ImageChannelCombine>();
    registerProcessor<ImageChannelSelect>();
    registerProcessor<ImageColorMapping>();
    registerProcessor<ImageCompositeProcessorGL>();
    registerProcessor<ImageGamma>();
    registerProcessor<ImageGradient>();
    registerProcessor<ImageGrayscale>();
    registerProcessor<ImageHighPass>();
    registerProcessor<ImageInvert>();
    registerProcessor<ImageLayer>();
    registerProcessor<ImageLayout3D>();
    registerProcessor<ImageLayoutGL>();
    registerProcessor<ImageLowPass>();
    registerProcessor<ImageMixer>();
    registerProcessor<ImageNormalizationProcessor>();
    registerProcessor<ImageOverlayGL>();
    registerProcessor<ImageResample>();
    registerProcessor<ImageScaling>();
    registerProcessor<ImageSubsetGL>();
    registerProcessor<Jacobian2D>();
    registerProcessor<LayerBinary>();
    registerProcessor<LayerColorMapping>();
    registerProcessor<LayerGradient>();
    registerProcessor<LayerGrayscale>();
    registerProcessor<LayerInvert>();
    registerProcessor<LayerNormalization>();
    registerProcessor<LayerRenderer>();
    registerProcessor<LayerShader>();
    registerProcessor<LightVolumeRaycaster>();
    registerProcessor<RibbonRenderer>();
    registerProcessor<RowLayout>();
    registerProcessor<GridLayout>();

    // volume processing
    registerProcessor<TexturedIsosurfaceRenderer>();
    registerProcessor<VectorMagnitudeProcessor>();
    registerProcessor<Volume2DMapping>();
    registerProcessor<VolumeBinary>();
    registerProcessor<VolumeCombiner>();
    registerProcessor<VolumeDiff>();
    registerProcessor<VolumeGradientMagnitude>();
    registerProcessor<VolumeGradientProcessor>();
    registerProcessor<VolumeLowPass>();
    registerProcessor<VolumeMapping>();
    registerProcessor<VolumeMask>();
    registerProcessor<VolumeMasker>();
    registerProcessor<VolumeMerger>();
    registerProcessor<VolumeNormalizationProcessor>();
    registerProcessor<VolumeRegionShrink>();
    registerProcessor<VolumeShader>();

    registerDataVisualizer(std::make_unique<VolumeRaycastVisualizer>(app));
    registerDataVisualizer(std::make_unique<VolumeSliceVisualizer>(app));
    registerDataVisualizer(std::make_unique<ImageVisualizer>(app));
    registerDataVisualizer(std::make_unique<ImageBackgroundVisualizer>(app));
    registerDataVisualizer(std::make_unique<LayerVisualizer>(app));
    registerDataVisualizer(std::make_unique<MeshVisualizer>(app));
}

int BaseGLModule::getVersion() const { return 13; }

std::unique_ptr<VersionConverter> BaseGLModule::getConverter(int version) const {
    return std::make_unique<Converter>(version);
}

BaseGLModule::Converter::Converter(int version) : version_(version) {}

namespace {

bool updateV0(TxElement* root) {
    bool res = false;

    const auto makerulesV1 = []() {
        std::vector<xml::IdentifierReplacement> repl = {
            // MeshRenderProcessorGL
            {{xml::Kind::processor("org.inviwo.GeometryRenderGL"),
              xml::Kind::inport("org.inviwo.MeshFlatMultiInport")},
             "geometry.inport",
             "geometry"},
            {{xml::Kind::processor("org.inviwo.GeometryRenderGL"),
              xml::Kind::outport("org.inviwo.ImageOutport")},
             "image.outport",
             "image"},

            // HeightFieldRenderGL
            {{xml::Kind::processor("org.inviwo.HeightFieldRenderGL"),
              xml::Kind::inport("org.inviwo.MeshFlatMultiInport")},
             "geometry.inport",
             "geometry"},
            {{xml::Kind::processor("org.inviwo.HeightFieldRenderGL"),
              xml::Kind::outport("org.inviwo.ImageOutport")},
             "image.outport",
             "image"},
            {{xml::Kind::processor("org.inviwo.HeightFieldRenderGL"),
              xml::Kind::inport("org.inviwo.ImageInport")},
             "heightfield.inport",
             "heightfield"},
            {{xml::Kind::processor("org.inviwo.HeightFieldRenderGL"),
              xml::Kind::inport("org.inviwo.ImageInport")},
             "texture.inport",
             "texture"},
            {{xml::Kind::processor("org.inviwo.HeightFieldRenderGL"),
              xml::Kind::inport("org.inviwo.ImageInport")},
             "normalmap.inport",
             "normalmap"},

            // HeightFieldMapper
            {{xml::Kind::processor("org.inviwo.HeightFieldMapper"),
              xml::Kind::inport("org.inviwo.ImageInport")},
             "image.inport",
             "image"},
            {{xml::Kind::processor("org.inviwo.HeightFieldMapper"),
              xml::Kind::outport("org.inviwo.ImageOutport")},
             "image.outport",
             "heightfield"},

            // Background
            {{xml::Kind::processor("org.inviwo.Background"),
              xml::Kind::property("org.inviwo.ButtonProperty")},
             "Switch colors",
             "switchColors"},

            // ImageSourceSeries
            {{xml::Kind::processor("org.inviwo.ImageSourceSeries"),
              xml::Kind::outport("org.inviwo.ImageOutport")},
             "image.outport",
             "outputImage"},

            // Mesh2DRenderProcessorGL
            {{xml::Kind::processor("org.inviwo.Mesh2DRenderProcessorGL"),
              xml::Kind::inport("org.inviwo.MeshFlatMultiInport")},
             "geometry.inport",
             "inputMesh"},
            {{xml::Kind::processor("org.inviwo.Mesh2DRenderProcessorGL"),
              xml::Kind::outport("org.inviwo.ImageOutport")},
             "image.outport",
             "outputImage"},

            // DrawPoints
            {{xml::Kind::processor("org.inviwo.DrawPoints"),
              xml::Kind::inport("org.inviwo.ImageInport")},
             "image.inport",
             "inputImage"},
            {{xml::Kind::processor("org.inviwo.DrawPoints"),
              xml::Kind::outport("org.inviwo.ImageOutport")},
             "image.outport",
             "outputImage"},

            // VolumeDiff
            {{xml::Kind::processor("org.inviwo.VolumeDiff"),
              xml::Kind::inport("org.inviwo.VolumeInport")},
             "vol2",
             "volume2"},
        };

        const std::vector<std::pair<std::string, std::string>> imageGLrepl = {
            {"FindEdges", "img_findedges.frag"},    {"ImageBinary", "img_binary.frag"},
            {"ImageGamma", "img_gamma.frag"},       {"ImageGradient", "imagegradient.frag"},
            {"ImageGrayscale", "img_graysc.frag"},  {"ImageLowPass", "img_lowpass.frag"},
            {"ImageHighPass", "img_highpass.frag"}, {"ImageMapping", "img_mapping.frag"},
            {"ImageInvert", "img_invert.frag"},     {"ImageNormalization", "img_normalize.frag"},
            {"ImageResample", "img_resample.frag"}};

        for (const auto& [identifier, shader] : imageGLrepl) {
            const xml::IdentifierReplacement inport = {
                {xml::Kind::processor("org.inviwo." + identifier),
                 xml::Kind::inport("org.inviwo.ImageInport")},
                shader + "inport",
                "inputImage"};
            const xml::IdentifierReplacement outport = {
                {xml::Kind::processor("org.inviwo." + identifier),
                 xml::Kind::outport("org.inviwo.ImageOutport")},
                shader + "outport",
                "outputImage"};
            repl.push_back(inport);
            repl.push_back(outport);
        }

        const std::vector<std::pair<std::string, std::string>> volumeGLrepl = {
            {"VolumeGradient", "volume_gradient.frag"},
            {"VolumeBinary", "volume_binary.frag"},
            {"VolumeDiff", "volume_difference.frag"},
            {"VectorMagnitude", "vectormagnitudeprocessor.frag"},
            {"VolumeGradientMagnitude", "volumegradientmagnitude.frag"},
            {"VolumeLowPass", "volume_lowpass.frag"},
            {"VolumeMapping", "volume_mapping.frag"},
            {"VolumeMerger", "volumemerger.frag"}};

        for (const auto& i : volumeGLrepl) {
            const xml::IdentifierReplacement inport = {
                {xml::Kind::processor("org.inviwo." + i.first),
                 xml::Kind::inport("org.inviwo.VolumeInport")},
                i.second + "inport",
                "inputVolume"};
            const xml::IdentifierReplacement outport = {
                {xml::Kind::processor("org.inviwo." + i.first),
                 xml::Kind::outport("org.inviwo.VolumeOutport")},
                i.second + "outport",
                "outputVolume"};
            repl.push_back(inport);
            repl.push_back(outport);
        }

        return repl;
    };

    const auto replV1 = makerulesV1();
    res |= xml::changeIdentifiers(root, replV1);

    return res;
}

bool updateV1(TxElement* root) {
    bool res = false;
    res |= xml::changeIdentifier(root,
                                 {{xml::Kind::processor("org.inviwo.Background"),
                                   xml::Kind::property("org.inviwo.FloatVec4Property")}},
                                 "color1", "bgColor1");
    res |= xml::changeIdentifier(root,
                                 {{xml::Kind::processor("org.inviwo.Background"),
                                   xml::Kind::property("org.inviwo.FloatVec4Property")}},
                                 "color2", "bgColor2");
    return res;
}

bool updateV2(TxElement* root) {
    bool res = false;
    res |= xml::changeIdentifier(root,
                                 {{xml::Kind::processor("org.inviwo.LineRenderer"),
                                   xml::Kind::property("org.inviwo.FloatProperty")}},
                                 "antialising", "antialiasing");
    return res;
}

bool updateV3(TxElement* root) {
    bool res = false;
    const std::vector<xml::IdentifierReplacement> repl{
        {{xml::Kind::processor("org.inviwo.SphereRenderer"),
          xml::Kind::property("org.inviwo.CompositeProperty"),
          xml::Kind::property("org.inviwo.BoolProperty")},
         "overrideSphereRadius",
         "forceRadius"},
        {{xml::Kind::processor("org.inviwo.SphereRenderer"),
          xml::Kind::property("org.inviwo.CompositeProperty"),
          xml::Kind::property("org.inviwo.FloatProperty")},
         "customRadius",
         "defaultRadius"},
        {{xml::Kind::processor("org.inviwo.SphereRenderer"),
          xml::Kind::property("org.inviwo.CompositeProperty"),
          xml::Kind::property("org.inviwo.BoolProperty")},
         "overrideSphereColor",
         "forceColor"},
        {{xml::Kind::processor("org.inviwo.SphereRenderer"),
          xml::Kind::property("org.inviwo.CompositeProperty"),
          xml::Kind::property("org.inviwo.FloatVec4Property")},
         "customColor",
         "defaultColor"},

        {{xml::Kind::processor("org.inviwo.CubeRenderer"),
          xml::Kind::property("org.inviwo.CompositeProperty"),
          xml::Kind::property("org.inviwo.BoolProperty")},
         "overrideCubeSize",
         "forceSize"},
        {{xml::Kind::processor("org.inviwo.CubeRenderer"),
          xml::Kind::property("org.inviwo.CompositeProperty"),
          xml::Kind::property("org.inviwo.FloatProperty")},
         "customSize",
         "defaultSize"},
        {{xml::Kind::processor("org.inviwo.CubeRenderer"),
          xml::Kind::property("org.inviwo.CompositeProperty"),
          xml::Kind::property("org.inviwo.BoolProperty")},
         "overrideCubeColor",
         "forceColor"},
        {{xml::Kind::processor("org.inviwo.CubeRenderer"),
          xml::Kind::property("org.inviwo.CompositeProperty"),
          xml::Kind::property("org.inviwo.FloatVec4Property")},
         "customColor",
         "defaultColor"},

        {{xml::Kind::processor("org.inviwo.TubeRendering"),
          xml::Kind::property("org.inviwo.SimpleLightingProperty")},
         "light",
         "lighting"},
        {{xml::Kind::processor("org.inviwo.TubeRendering"),
          xml::Kind::property("org.inviwo.FloatProperty")},
         "radius",
         "defaultRadius"}};
    res |= xml::changeIdentifiers(root, repl);
    return res;
}

bool updateV4(TxElement* root) {
    bool res = false;
    res |= xml::changeAttributeRecursive(root,
                                         {xml::Kind::processor("org.inviwo.SplitImage"),
                                          xml::Kind::property("org.inviwo.BoolCompositeProperty"),
                                          xml::Kind::property("org.inviwo.FloatVec4Property")},
                                         "identifier", "triColor", "hoverColor");
    res |= xml::changeAttributeRecursive(
        root,
        {{xml::Kind::processor("org.inviwo.SplitImage"),
          xml::Kind::property("org.inviwo.BoolCompositeProperty")}},
        "type", "org.inviwo.BoolCompositeProperty", "org.inviwo.SplitterProperty");
    return res;
}

bool updateV5(TxElement* root) {
    bool res = false;
    for (auto&& [path, newName] : {std::pair{"sphereProperties.defaultRadius", "radius"},
                                   std::pair{"sphereProperties.forceRadius", "overrideRadius"},
                                   std::pair{"sphereProperties.defaultColor", "color"},
                                   std::pair{"sphereProperties.forceColor", "overrideColor"},
                                   std::pair{"clipping.clipMode", "mode"}}) {

        res |= xml::renamePropertyIdentifier(root, "org.inviwo.SphereRenderer", path, newName);
        res |= xml::renamePropertyIdentifier(root, "org.inviwo.SphereRasterizer", path, newName);
    }

    xml::visitMatchingNodesRecursive(
        root,
        {.name = "Processor",
         .attributes = {{.name = "type", .value = "org.inviwo.SphereRenderer"}}},
        [&](TxElement* prop) {
            if (auto* color = xml::getElement(prop,
                                              "Properties/Property&identifier=sphereProperties/"
                                              "Properties/Property&identifier=color")) {

                auto* alpha = color->Clone();

                color->SetAttribute("type", "org.inviwo.FloatVec3Property");

                alpha->ToElement()->SetAttribute("identifier", "alpha");
                alpha->ToElement()->SetAttribute("type", "org.inviwo.FloatProperty");
                if (auto* value = alpha->FirstChildElement()) {
                    const auto a = value->GetAttribute("w");
                    value->SetAttribute("content", a);
                    color->Parent()->LinkEndChild(alpha);
                }

                res |= true;
            }
        });
    return res;
}

bool updateV6(TxElement* root) {
    bool res = false;
    TraversingVersionConverter conv{[&](TxElement* node) -> bool {
        const auto& key = node->Value();
        if (key != "Processor") return true;
        if (node->GetAttribute("type") != "org.inviwo.AxisAlignedCutPlane") {
            return true;
        }
        if (auto* disableTF = xml::getElement(node, "Properties/Property&identifier=disableTF")) {

            disableTF->SetAttribute("identifier", "applyTF");
            if (auto* elem = xml::getElement(disableTF, "displayName")) {
                elem->SetAttribute("content", "Apply TF");
            }
            // flip checked state
            if (auto* value = xml::getElement(disableTF, "value")) {
                if (value->GetAttribute("content") == "0") {
                    value->SetAttribute("content", "1");
                } else {
                    value->SetAttribute("content", "0");
                }
            }
            res = true;
        }

        for (auto&& [path, newIdentifier, newDisplayName, sliceIdentifier] :
             {std::tuple{"x", "xAxis", "X Axis", "sliceX"},
              std::tuple{"y", "yAxis", "Z Axis", "sliceY"},
              std::tuple{"z", "zAxis", "Z Axis", "sliceZ"}}) {

            if (auto* prop =
                    xml::getElement(node, fmt::format("Properties/Property&identifier={}", path))) {
                prop->SetAttribute("identifier", newIdentifier);
                if (auto* elem = xml::getElement(prop, "displayName")) {
                    elem->SetAttribute("content", newDisplayName);
                }
                if (auto* slice = xml::getElement(prop, "Properties/Property&identifier=slice")) {
                    slice->SetAttribute("identifier", sliceIdentifier);
                }
                res = true;
            }
        }
        return true;
    }};
    conv.convert(root);
    return res;
}

bool updateV7(TxElement* root) {
    bool res = false;
    res |= xml::changeAttributeRecursive(root, {{xml::Kind::processor("org.inviwo.ImageMapping")}},
                                         "type", "org.inviwo.ImageMapping",
                                         "org.inviwo.ImageColorMapping");
    res |= xml::changeAttributeRecursive(root, {{xml::Kind::processor("org.inviwo.LayerMapping")}},
                                         "type", "org.inviwo.LayerMapping",
                                         "org.inviwo.LayerColorMapping");
    return res;
}

bool updateV8(TxElement* root) {
    bool res = false;
    res |= xml::renamePropertyIdentifier(root, "org.inviwo.MultichannelRaycaster",
                                         "transfer-functions", "transferfunctions");
    res |= xml::renamePortIdentifier(root, "org.inviwo.LightingRaycaster", "entry-points", "entry");
    res |= xml::renamePortIdentifier(root, "org.inviwo.LightingRaycaster", "exit-points", "exit");
    return res;
}

bool updateV9(TxElement* root) {
    bool res = false;
    TraversingVersionConverter conv{[&](TxElement* node) {
        if (const auto& key = node->Value(); key != "Processor") return true;
        if (node->GetAttribute("type") != "org.inviwo.VolumeSliceGL") {
            return true;
        }
        if (auto* tfGroup = xml::getElement(node, "Properties/Property&identifier=tfGroup")) {
            if (auto* tf =
                    xml::getElement(tfGroup, "Properties/Property&identifier=transferFunction")) {
                if (auto* value = xml::getElement(tf, "visible")) {
                    value->SetAttribute("content", "1");
                }
            }
            if (auto* alphaOffset =
                    xml::getElement(tfGroup, "Properties/Property&identifier=alphaOffset")) {
                if (auto* value = xml::getElement(alphaOffset, "visible")) {
                    value->SetAttribute("content", "1");
                }
            }

            if (auto* properties = xml::getElement(tfGroup, "Properties")) {
                if (auto* tfMapping = xml::getElement(
                        tfGroup, "Properties/Property&identifier=tfMappingEnabled")) {
                    tfMapping->SetAttribute("identifier", "checked");
                    tfMapping->SetAttribute("displayName", "");
                    properties->InsertEndChild(*tfMapping);
                }
            }
            tfGroup->SetAttribute("type", "org.inviwo.BoolCompositeProperty");
            res = true;
        }

        return true;
    }};

    res |= xml::changeAttributeRecursive(
        root, {{xml::Kind::processor("org.inviwo.VolumeSliceExtractor")}}, "type",
        "org.inviwo.ImageMapping", "org.inviwo.ImageColorMapping");
    conv.convert(root);
    return res;
}

bool updateV10(TxElement* root) {
    bool res = false;
    res |= xml::renamePropertyIdentifier(root, "org.inviwo.LayerNormalization", "zeroCentered",
                                         "signNormalized");
    res |= xml::renamePropertyIdentifier(root, "org.inviwo.ImageNormalization", "zeroCentered",
                                         "signNormalized");
    return res;
}

bool updateV11(TxElement* root) {
    bool res = false;
    TraversingVersionConverter conv{[&](TxElement* node) -> bool {
        if (const auto& key = node->Value(); key != "Processor") return true;
        const auto& type = node->GetAttribute("type");

        if (type == "org.inviwo.RowLayout") {
            node->SetAttribute("type", "org.inviwo.ColumnLayout");
            node->SetAttribute("displayName", "Column Layout");

            if (auto* splitters =
                    xml::getElement(node, "Properties/Property&identifier=splitters")) {
                splitters->SetAttribute("identifier", "horizontalSplitters");

                xml::changeAttributeRecursive(
                    splitters, {{xml::Kind::property("org.inviwo.FloatProperty")}}, "type",
                    "org.inviwo.FloatProperty", "org.inviwo.DoubleProperty");
            }
        }

        if (type == "org.inviwo.ColumnLayout") {
            node->SetAttribute("type", "org.inviwo.RowLayout");
            node->SetAttribute("displayName", "Row Layout");

            if (auto* splitters =
                    xml::getElement(node, "Properties/Property&identifier=splitters")) {
                splitters->SetAttribute("identifier", "verticalSplitters");

                xml::changeAttributeRecursive(
                    splitters, {{xml::Kind::property("org.inviwo.FloatProperty")}}, "type",
                    "org.inviwo.FloatProperty", "org.inviwo.DoubleProperty");
            }
        }

        res = true;
        return true;
    }};
    conv.convert(root);
    return res;
}

bool updateV12(TxElement* root) {
    bool res = false;
    xml::visitMatchingNodesRecursive(
        root,
        {.name = "Processor", .attributes = {{.name = "type", .value = "org.inviwo.Background"}}},
        [&](TxElement* node) {
            auto* props = xml::getElement(node, "Properties");
            if (!props) {
                props = xml::createNode("Properties", node);
                res |= true;
            }

            auto* bgColor1 = xml::getElement(props, "Property&identifier=bgColor1");
            if (!bgColor1) {
                bgColor1 = xml::createNode(
                    "Property&type=org.inviwo.FloatVec4Property&identifier=bgColor1", props);
            }
            if (const auto* value = xml::getElement(bgColor1, "value"); !value) {
                xml::createNode("value&x=0.0&y=0.0&z=0.0&w=1.0", bgColor1);
                res |= true;
            }

            auto* bgColor2 = xml::getElement(props, "Property&identifier=bgColor2");
            if (!bgColor2) {
                bgColor2 = xml::createNode(
                    "Property&type=org.inviwo.FloatVec4Property&identifier=bgColor2", props);
                res |= true;
            }
            if (const auto* value = xml::getElement(bgColor2, "value"); !value) {
                xml::createNode("value&x=1.0&y=1.0&z=1.0&w=1.0", bgColor2);
                res |= true;
            }

            auto* style = xml::getElement(node, "Properties/Property&identifier=backgroundStyle");
            if (!style) {
                style = xml::createNode(
                    "Property&type=org.inviwo.OptionPropertyEnumInt&identifier=backgroundStyle",
                    props);
                res |= true;
            }
            if (const auto* selectedIdentifier = xml::getElement(style, "selectedIdentifier");
                !selectedIdentifier) {
                xml::createNode("selectedIdentifier&content=linearGradientVertical", style);
                res |= true;
            }
        });
    return res;
}

}  // namespace

bool BaseGLModule::Converter::convert(TxElement* root) {
    bool res = false;
    switch (version_) {
        case 0:  res |= updateV0(root); [[fallthrough]];
        case 1:  res |= updateV1(root); [[fallthrough]];
        case 2:  res |= updateV2(root); [[fallthrough]];
        case 3:  res |= updateV3(root); [[fallthrough]];
        case 4:  res |= updateV4(root); [[fallthrough]];
        case 5:  res |= updateV5(root); [[fallthrough]];
        case 6:  res |= updateV6(root); [[fallthrough]];
        case 7:  res |= updateV7(root); [[fallthrough]];
        case 8:  res |= updateV8(root); [[fallthrough]];
        case 9:  res |= updateV9(root); [[fallthrough]];
        case 10: res |= updateV10(root); [[fallthrough]];
        case 11: res |= updateV11(root); [[fallthrough]];
        case 12: res |= updateV12(root); return res;
        default: return false;  // No changes
    }
}

}  // namespace inviwo
