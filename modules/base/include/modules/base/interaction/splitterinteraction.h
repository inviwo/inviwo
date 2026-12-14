/*********************************************************************************
 *
 * Inviwo - Interactive Visualization Workshop
 *
 * Copyright (c) 2021-2026 Inviwo Foundation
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
#include <modules/base/datastructures/splittersettings.h>
#include <inviwo/core/interaction/pickingmapper.h>

#include <functional>

namespace inviwo {

class Processor;
class PickingEvent;

/** Picking IDs, hover and drag interaction for a list of parallel splitters. */
class IVW_MODULE_BASE_API SplitterInteraction {
public:
    using InvalidateCallback = std::function<void()>;
    using DragCallback = std::function<void(float, int)>;

    explicit SplitterInteraction(Processor* processor);
    SplitterInteraction(const SplitterInteraction&) = delete;
    SplitterInteraction& operator=(const SplitterInteraction&) = delete;

    void setInvalidateAction(InvalidateCallback callback);
    void setDragAction(DragCallback callback);
    void configure(splitter::Direction direction, size_t count);
    int hovered() const { return hoveredSplitter_; }
    const PickingMapper& mapper() const { return pickingMapper_; }

private:
    void handlePickingEvent(PickingEvent* e);

    InvalidateCallback invalidate_;
    DragCallback dragAction_;
    PickingMapper pickingMapper_;
    int hoveredSplitter_ = -1;
    splitter::Direction currentDirection_ = splitter::Direction::Vertical;
};

}  // namespace inviwo
