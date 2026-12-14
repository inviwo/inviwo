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
#include <modules/base/viewmanager.h>
#include <inviwo/core/ports/imageport.h>
#include <inviwo/core/processors/processor.h>
#include <inviwo/core/properties/compositeproperty.h>
#include <inviwo/core/properties/minmaxproperty.h>
#include <inviwo/core/properties/optionproperty.h>
#include <inviwo/core/properties/ordinalproperty.h>

namespace inviwo {

/** Shared layout, resize negotiation and interaction for tiled image processors. */
class IVW_MODULE_BASE_API ImageLayoutBase : public Processor {
public:
    enum class Layout {
        Single,
        HorizontalSplit,
        VerticalSplit,
        CrossSplit,
        ThreeLeftOneRight,
        ThreeRightOneLeft,
        HorizontalSplitMultiple,
        VerticalSplitMultiple,
    };

    ImageLayoutBase();
    virtual ~ImageLayoutBase();

    virtual void propagateEvent(Event*, Outport* source) override;

    /**
     * Return true if dimensions of connected port is greater than zero.
     * @param inport This processor's inport
     * @param outport Another processor's outport
     */
    virtual bool isConnectionActive(Inport* from, Outport* to) const override;

protected:
    void updateViewports(ivec2 dim, bool force = false);
    void onStatusChange(bool propagate = true);

    ImageMultiInport multiInport_;
    ImageOutport outport_;

    ViewManager viewManager_;

private:
    OptionProperty<Layout> layout_;
    FloatProperty horizontalSplitter_;
    FloatProperty verticalSplitter_;
    FloatProperty vertical3Left1RightSplitter_;
    FloatProperty vertical3Right1LeftSplitter_;

    CompositeProperty bounds_;
    // Bounds for vertical splitters
    IntMinMaxProperty leftMinMax_;
    IntMinMaxProperty rightMinMax_;
    // Bounds for horizontal splitters
    IntMinMaxProperty topMinMax_;
    IntMinMaxProperty bottomMinMax_;

    Layout currentLayout_;
    ivec2 currentDim_;
};

}  // namespace inviwo
