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

#include <modules/base/processors/imagesubsetbase.h>

#include <inviwo/core/datastructures/image/image.h>
#include <inviwo/core/interaction/events/gestureevent.h>
#include <inviwo/core/interaction/events/mouseevent.h>
#include <inviwo/core/interaction/events/touchevent.h>
#include <inviwo/core/interaction/events/wheelevent.h>
#include <inviwo/core/network/networklock.h>

#include <algorithm>

namespace inviwo {

ImageSubsetBase::ImageSubsetBase()
    : inport_("inputImage", "Image to extract region from."_help, OutportDeterminesSize::Yes)
    , outport_("outputImage", "Extracted region."_help, DataVec4UInt8::get(),
               HandleResizeEvents::No)
    , rangeX_("rangeX", "X Slices", "Min/max pixel along horizontal axis."_help, 0, 256, 0, 256, 1,
              1)
    , rangeY_("rangeY", "Y Slices", "Min/max pixel along vertical axis."_help, 0, 256, 0, 256, 1,
              1) {
    addPorts(inport_, outport_);
    addProperties(rangeX_, rangeY_);
    // Preserve the saved coordinate range so a new image can scale the selection.
    rangeX_.setSerializationMode(PropertySerializationMode::All);
    rangeY_.setSerializationMode(PropertySerializationMode::All);
}

void ImageSubsetBase::process() {
    const auto image = inport_.getData();
    const auto dims = image->getDimensions();
    if (dims != size2_t{rangeX_.getRangeMax(), rangeY_.getRangeMax()}) {
        dragging_ = false;
        rangeX_.setRangeNormalized({0, dims.x});
        rangeY_.setRangeNormalized({0, dims.y});
        rangeX_.setCurrentStateAsDefault();
        rangeY_.setCurrentStateAsDefault();
    }

    const size2_t offset{rangeX_.getStart(), rangeY_.getStart()};
    const auto size = size2_t{rangeX_.getEnd(), rangeY_.getEnd()} - offset;
    if (size == dims) {
        outport_.setData(image);
    } else {
        renderSubset(*image, offset, size);
    }
}

void ImageSubsetBase::startPan(ivec2 pos) {
    rangePressedX_ = rangeX_.get();
    rangePressedY_ = rangeY_.get();
    pressedPos_ = pos;
    dragging_ = true;
}

void ImageSubsetBase::pan(ivec2 from, ivec2 to) {
    if (!dragging_) return;
    const auto translate = [](int delta, ivec2 pressed, const IntSizeTMinMaxProperty& range) {
        // Clamp the translation once for both ends so the region keeps its size.
        const auto min = static_cast<int>(range.getRangeMin()) - pressed.x;
        const auto max = static_cast<int>(range.getRangeMax()) - pressed.y;
        return size2_t{pressed + std::clamp(delta, min, max)};
    };
    const NetworkLock lock(this);
    rangeX_.set(translate(from.x - to.x, rangePressedX_, rangeX_));
    rangeY_.set(translate(from.y - to.y, rangePressedY_, rangeY_));
}

void ImageSubsetBase::invokeEvent(Event* event) {
    // The crop owns pointer interaction. Do not pan or zoom the upstream camera.
    if (const auto* mouse = event->getAs<MouseEvent>()) {
        if (mouse->button() == MouseButton::Left && mouse->state() == MouseState::Press) {
            startPan(ivec2{mouse->pos()});
        } else if (mouse->buttonState() == MouseButton::Left &&
                   mouse->state() == MouseState::Move) {
            pan(pressedPos_, ivec2{mouse->pos()});
        } else if (mouse->state() == MouseState::Release) {
            dragging_ = false;
        }
    } else if (const auto* touch = event->getAs<TouchEvent>()) {
        // A single touch on a trackpad only moves the cursor.
        const bool pad = touch->getDevice() &&
                         touch->getDevice()->getType() == TouchDevice::DeviceType::TouchPad;
        const auto& points = touch->touchPoints();
        if (pad ? points.size() > 1 : points.size() == 1) {
            const auto& point = points[pad ? 1 : 0];
            const ivec2 pos{point.pos()};
            if (point.state() == TouchState::Started) startPan(pos);
            pan(pressedPos_, pos);
            if (point.state() == TouchState::Finished) dragging_ = false;
        } else {
            dragging_ = false;
        }
    } else if (!event->getAs<WheelEvent>() && !event->getAs<GestureEvent>()) {
        return Processor::invokeEvent(event);
    }
    event->markAsUsed();
}

}  // namespace inviwo
