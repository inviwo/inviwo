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

#include <inviwo/core/ports/imageport.h>
#include <inviwo/core/processors/processor.h>
#include <inviwo/core/processors/processorinfo.h>
#include <inviwo/core/properties/boolcompositeproperty.h>
#include <inviwo/core/properties/boolproperty.h>
#include <inviwo/core/properties/compositeproperty.h>
#include <inviwo/core/properties/invalidationlevel.h>
#include <inviwo/core/properties/optionproperty.h>
#include <inviwo/core/properties/ordinalproperty.h>
#include <inviwo/core/properties/propertysemantics.h>
#include <inviwo/core/util/glmvec.h>
#include <inviwo/core/util/staticstring.h>
#include <modules/base/viewmanager.h>

#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace inviwo {
class Deserializer;
class Event;
class Outport;

/** Overlay position, size, anchor and compositing mode in a top-left coordinate system. */
class IVW_MODULE_BASE_API ImageOverlayProperty : public CompositeProperty {
public:
    enum class Positioning : std::uint8_t { Relative, Absolute };
    enum class BlendMode : std::uint8_t { Replace, Over };

    ImageOverlayProperty(std::string identifier, std::string displayName,
                         InvalidationLevel invalidationLevel = InvalidationLevel::InvalidOutput,
                         PropertySemantics semantics = PropertySemantics::Default);
    virtual ~ImageOverlayProperty() = default;

    void setViewDimensions(ivec2 viewDim);

    const ivec4& getViewport() const;

    BlendMode getBlendMode() const;

private:
    virtual void deserialize(Deserializer& d) override;
    void updateViewport();
    void updateVisibilityState();

    FloatVec2Property pos_;   //<! relative position [0,1]
    FloatVec2Property size_;  //<! relative size[0,1]

    IntVec2Property absolutePos_;   //<! absolute position [pixel]
    IntVec2Property absoluteSize_;  //<! absolute size [pixel]

    FloatVec2Property anchorPos_;

    OptionProperty<BlendMode> blendMode_;

    // consider absolute positioning
    OptionProperty<Positioning> positioningMode_;
    OptionProperty<Positioning> sizeMode_;

    ivec2 viewDimensions_;
    ivec4 viewport_;

    bool isDeserializing_;
};

/** Shared viewport, resize and event handling for a single image over a main view. */
class IVW_MODULE_BASE_API ImageOverlayBase : public Processor {
public:
    void propagateEvent(Event* event, Outport* source) override;

protected:
    explicit ImageOverlayBase(std::unique_ptr<ImageOverlayProperty> property,
                              OutportDeterminesSize inputSize = OutportDeterminesSize::No);
    void updateViewports(ivec2 dim, bool force = false);
    void onStatusChange(bool forceResize = false);

    ImageInport inport_;
    ImageInport overlayPort_;
    ImageOutport outport_;

    BoolProperty enabled_;
    BoolProperty overlayInteraction_;  //<! allows to interact with overlay images, otherwise only
                                       // the source image will receive interaction events
    BoolProperty passThroughEvent_;

    std::unique_ptr<ImageOverlayProperty> overlayProperty_;

    BoolCompositeProperty border_;
    FloatVec4Property borderColor_;
    IntProperty borderWidth_;

private:
    ViewManager viewManager_;
    ivec2 currentDim_{0};
};

}  // namespace inviwo
