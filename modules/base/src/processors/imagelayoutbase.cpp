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

#include <modules/base/processors/imagelayoutbase.h>

#include <inviwo/core/interaction/events/event.h>
#include <inviwo/core/interaction/events/resizeevent.h>
#include <inviwo/core/ports/outport.h>
#include <inviwo/core/util/assertion.h>
#include <inviwo/core/util/rendercontext.h>

#include <algorithm>
#include <iterator>
#include <limits>
#include <ranges>
#include <vector>

namespace inviwo {

ImageLayoutBase::ImageLayoutBase()
    : Processor()
    , multiInport_("multiinport", "Multi-inport for multiple images."_help)
    , outport_("outport", "Resulting layout of input images"_help)
    , layout_("layout", "Layout", "Applied layout"_help,
              {{"single", "Single", Layout::Single},
               {"horizontalSplit", "Horizontal Split", Layout::HorizontalSplit},
               {"verticalSplit", "Vertical Split", Layout::VerticalSplit},
               {"crossSplit", "Cross Split", Layout::CrossSplit},
               {"threeRightOneLeftSplit", "Three Left, One Right", Layout::ThreeLeftOneRight},
               {"threeLeftOneRightSplit", "Three Right, One Left", Layout::ThreeRightOneLeft},
               {"horizontalSplitMultiple", "Horizontal Split Multiple",
                Layout::HorizontalSplitMultiple},
               {"verticalSplitMultiple", "Vertical Split Multiple", Layout::VerticalSplitMultiple}},
              3)

    , horizontalSplitter_("horizontalSplitter", "Horizontal Split", 0.5f, 0.f, 1.f)
    , verticalSplitter_("verticalSplitter", "Vertical Split", 0.5f, 0.f, 1.f)
    , vertical3Left1RightSplitter_("vertical3Left1RightSplitter", "Split Position", 1.0f / 3.0f,
                                   0.f, 1.f)
    , vertical3Right1LeftSplitter_("vertical3Right1LeftSplitter", "Split Position", 2.0f / 3.0f,
                                   0.f, 1.f)
    , bounds_("bounds", "Min/Max dimensions (px)",
              "Minimum and maximum size in pixels of the corresponding side."_help)
    , leftMinMax_("leftMinMax", "Left", 0, std::numeric_limits<int>::max(), 0,
                  std::numeric_limits<int>::max(), 1, 0, InvalidationLevel::InvalidOutput,
                  PropertySemantics::Text)  // note, min 1 to avoid zero size
    , rightMinMax_("rightMinMax", "Right", 0, std::numeric_limits<int>::max(), 0,
                   std::numeric_limits<int>::max(), 1, 0, InvalidationLevel::InvalidOutput,
                   PropertySemantics::Text)
    , topMinMax_("topMinMax", "Top", 0, std::numeric_limits<int>::max(), 0,
                 std::numeric_limits<int>::max(), 0, 0, InvalidationLevel::InvalidOutput,
                 PropertySemantics::Text)
    , bottomMinMax_("bottomMinMax", "Bottom", 0, std::numeric_limits<int>::max(), 0,
                    std::numeric_limits<int>::max(), 1, 0, InvalidationLevel::InvalidOutput,
                    PropertySemantics::Text)
    , currentLayout_(Layout::CrossSplit)
    , currentDim_(0u, 0u) {

    addPort(multiInport_);
    multiInport_.setIsReadyUpdater([this]() {
        return multiInport_.isConnected() &&
               std::ranges::any_of(
                   std::views::zip(multiInport_.getConnectedOutports(), viewManager_.getViews()),
                   [](auto item) {
                       auto [port, view] = item;
                       return !view.empty() && port->isReady();
                   });
    });
    // Ensure that viewports are up-to-date
    // before isConnectionActive is called
    multiInport_.onConnect([this]() { updateViewports(currentDim_, true); });
    multiInport_.onDisconnect([this]() { updateViewports(currentDim_, true); });

    addPort(outport_);

    addProperty(layout_);

    horizontalSplitter_.setVisible(false);
    horizontalSplitter_.onChange([this]() { onStatusChange(); });
    addProperty(horizontalSplitter_);

    verticalSplitter_.setVisible(false);
    verticalSplitter_.onChange([this]() { onStatusChange(); });
    addProperty(verticalSplitter_);

    vertical3Left1RightSplitter_.setVisible(false);
    vertical3Left1RightSplitter_.onChange([this]() { onStatusChange(); });
    addProperty(vertical3Left1RightSplitter_);

    vertical3Right1LeftSplitter_.setVisible(false);
    vertical3Right1LeftSplitter_.onChange([this]() { onStatusChange(); });
    addProperty(vertical3Right1LeftSplitter_);

    const auto resize = [this]() {
        ResizeEvent e(currentDim_);
        propagateEvent(&e, &outport_);
    };
    leftMinMax_.onChange(resize);
    rightMinMax_.onChange(resize);
    topMinMax_.onChange(resize);
    bottomMinMax_.onChange(resize);
    bounds_.addProperties(leftMinMax_, rightMinMax_, topMinMax_, bottomMinMax_);
    addProperties(bounds_);

    layout_.onChange([this]() { onStatusChange(); });

    onStatusChange(false);
}

ImageLayoutBase::~ImageLayoutBase() = default;

void ImageLayoutBase::propagateEvent(Event* event, Outport* source) {
    if (!event->markAsVisited(this)) return;

    invokeEvent(event);
    if (event->hasBeenUsed()) return;

    if (const auto* resizeEvent = event->getAs<ResizeEvent>()) {
        // Note, no auto since we want a copy of the views
        const auto nonActive = viewManager_.getViews() |
                               std::views::transform([](auto& view) { return view.empty(); }) |
                               std::ranges::to<std::vector>();

        updateViewports(resizeEvent->size(), true);

        for (size_t i = 0; i < multiInport_.getNumberOfConnections(); ++i) {
            ResizeEvent e{i >= viewManager_.size() || viewManager_[i].empty()
                              ? size2_t{1, 1}
                              : size2_t{viewManager_[i].size}};
            multiInport_.propagateEvent(&e, multiInport_.getConnectedOutport(i));
        }

        if (!std::ranges::equal(viewManager_.getViews() |
                                    std::views::transform([](auto& view) { return view.empty(); }),
                                nonActive)) {
            multiInport_.readyUpdate();
            notifyObserversActiveConnectionsChange(this);
        }
    } else {
        const auto prop = [&](Event* newEvent, size_t ind) {
            if (ind < viewManager_.size() && ind < multiInport_.getNumberOfConnections()) {
                multiInport_.propagateEvent(newEvent, multiInport_.getConnectedOutport(ind));
            }
        };
        const auto propagated = viewManager_.propagateEvent(event, prop);
        if (!propagated && event->shouldPropagateTo(&multiInport_, this, source)) {
            multiInport_.propagateEvent(event);
        }
    }
}

void ImageLayoutBase::onStatusChange(bool propagate) {
    bool hVisible = false;        // horizontalSplitter_
    bool vVisible = false;        // verticalSplitter_
    bool v3LeftVisible = false;   // vertical3Left1RightSplitter_
    bool v3RightVisible = false;  // vertical3Right1LeftSplitter_

    bool boundsVisible = true;
    bool lVisible = false;  // leftMinMax_
    bool rVisible = false;  // rightMinMax_
    bool tVisible = false;  // topMinMax_
    bool bVisible = false;  // bottomMinMax_

    switch (layout_.getSelectedValue()) {
        case Layout::HorizontalSplit:
            hVisible = true;
            tVisible = true;
            bVisible = true;

            break;
        case Layout::VerticalSplit:
            vVisible = true;
            lVisible = true;
            rVisible = true;
            break;
        case Layout::CrossSplit:
            hVisible = true;
            vVisible = true;

            lVisible = true;
            rVisible = true;
            tVisible = true;
            bVisible = true;
            break;
        case Layout::ThreeLeftOneRight:
            v3LeftVisible = true;
            lVisible = true;
            rVisible = true;
            break;
        case Layout::ThreeRightOneLeft:
            v3RightVisible = true;
            lVisible = true;
            rVisible = true;
            break;
        case Layout::HorizontalSplitMultiple:
        case Layout::VerticalSplitMultiple:
        case Layout::Single:
        default:                              boundsVisible = false; break;
    }

    horizontalSplitter_.setVisible(hVisible);
    verticalSplitter_.setVisible(vVisible);
    vertical3Left1RightSplitter_.setVisible(v3LeftVisible);
    vertical3Right1LeftSplitter_.setVisible(v3RightVisible);

    bounds_.setVisible(boundsVisible);
    leftMinMax_.setVisible(lVisible);
    rightMinMax_.setVisible(rVisible);
    topMinMax_.setVisible(tVisible);
    bottomMinMax_.setVisible(bVisible);

    if (propagate) {
        RenderContext::getPtr()->activateDefaultRenderContext();
        ResizeEvent e(currentDim_);
        propagateEvent(&e, &outport_);
    }
}

bool ImageLayoutBase::isConnectionActive([[maybe_unused]] Inport* from, Outport* to) const {
    IVW_ASSERT(from == &multiInport_,
               "ImageLayoutBase was designed for one inport but isConnectionActive was called with "
               "another inport");
    const auto ports = multiInport_.getConnectedOutports();
    const auto portIt = std::ranges::find(ports, to);
    const auto id = static_cast<size_t>(std::distance(ports.begin(), portIt));
    if (id < viewManager_.size()) {
        // Note: We cannot use Outport dimensions since it might not exist
        return !viewManager_[id].empty();
    } else {
        // More connections than views
        return false;
    }
}

void ImageLayoutBase::updateViewports(ivec2 dim, bool force) {
    if (!force && (currentDim_ == dim) && (currentLayout_ == layout_.get())) return;  // no changes

    viewManager_.clear();
    if (dim.x <= 0 || dim.y <= 0) {
        currentDim_ = dim;
        isReady_.update();
        return;
    }
    const int smallWindowHeight = static_cast<int>(static_cast<float>(dim.y) / 3.0f);

    const int extra1 = dim.y % 3 >= 1 ? 1 : 0;  // add extra pixels to the small "windows" if the
    const int extra2 = dim.y % 3 >= 2 ? 1 : 0;  // size is not divisible by 3 to avoid black borders

    const auto rightMinMax =
        1.f - vec2(static_cast<float>(rightMinMax_.getEnd()) / static_cast<float>(dim.x),
                   static_cast<float>(rightMinMax_.getStart()) / static_cast<float>(dim.x));
    const auto bottomMinMax =
        1.f - vec2(static_cast<float>(topMinMax_.getEnd()) / static_cast<float>(dim.y),
                   static_cast<float>(topMinMax_.getStart()) / static_cast<float>(dim.y));
    // Bounds cannot be smaller/larger than output size
    const auto leftBounds = glm::min(*leftMinMax_, ivec2(dim.x));
    const auto bottomBounds = glm::min(*bottomMinMax_, ivec2(dim.y));

    const int midx =
        glm::clamp(static_cast<int>(glm::clamp(*verticalSplitter_, rightMinMax.x, rightMinMax.y) *
                                    static_cast<float>(dim.x)),
                   leftBounds.x, leftBounds.y);
    const int midy = glm::clamp(
        static_cast<int>(glm::clamp(*horizontalSplitter_, bottomMinMax.x, bottomMinMax.y) *
                         static_cast<float>(dim.y)),
        bottomBounds.x, bottomBounds.y);

    const int leftWindow3L1RX = glm::clamp(
        static_cast<int>(glm::clamp(*vertical3Left1RightSplitter_, rightMinMax.x, rightMinMax.y) *
                         static_cast<float>(dim.x)),
        leftBounds.x, leftBounds.y);
    const int leftWindow3R1LX = glm::clamp(
        static_cast<int>(glm::clamp(*vertical3Right1LeftSplitter_, rightMinMax.x, rightMinMax.y) *
                         static_cast<float>(dim.x)),
        leftBounds.x, leftBounds.y);

    const int portCount = static_cast<int>(multiInport_.getNumberOfConnections());

    const int widthMultiple = portCount > 1 ? dim.x / portCount : dim.x;
    const int heightMultiple = portCount > 1 ? dim.y / portCount : dim.y;

    const auto extraPixelsH = dim.y % std::max(1, portCount);
    const auto extraPixelsW = dim.x % std::max(1, portCount);

    int startH = 0;
    int startW = 0;

    switch (layout_.getSelectedValue()) {
        case Layout::HorizontalSplit:

            // #########
            // #   1   #
            // #-------#
            // #   2   #
            // #########
            // X, Y, W, H

            viewManager_.push_back(ivec4(0, midy, dim.x, dim.y - midy));
            viewManager_.push_back(ivec4(0, 0, dim.x, midy));
            break;
        case Layout::VerticalSplit:

            // #########
            // #   |   #
            // # 1 | 2 #
            // #   |   #
            // #########
            // X, Y, W, H

            viewManager_.push_back(ivec4(0, 0, midx, dim.y));
            viewManager_.push_back(ivec4(midx, 0, dim.x - midx, dim.y));
            break;
        case Layout::CrossSplit:

            // #########
            // # 1 | 2 #
            // #-------#
            // # 3 | 4 #
            // #########
            // X, Y, W, H

            viewManager_.push_back(ivec4(0, midy, midx, dim.y - midy));
            viewManager_.push_back(ivec4(midx, midy, dim.x - midx, dim.y - midy));
            viewManager_.push_back(ivec4(0, 0, midx, midy));
            viewManager_.push_back(ivec4(midx, 0, dim.x - midx, midy));
            break;
        case Layout::ThreeLeftOneRight:

            // #############
            // # 1 |       #
            // #---|       #
            // # 2 |   4   #
            // #---|       #
            // # 3 |       #
            // #############
            // X, Y, W, H

            viewManager_.push_back(ivec4(0, 2 * smallWindowHeight + extra1 + extra2,
                                         leftWindow3L1RX, smallWindowHeight));
            viewManager_.push_back(
                ivec4(0, smallWindowHeight + extra1, leftWindow3L1RX, smallWindowHeight + extra2));
            viewManager_.push_back(ivec4(0, 0, leftWindow3L1RX, smallWindowHeight + extra1));
            viewManager_.push_back(ivec4(leftWindow3L1RX, 0, dim.x - leftWindow3L1RX, dim.y));
            break;
        case Layout::ThreeRightOneLeft:

            // #############
            // #       | 1 #
            // #       |---#
            // #   4   | 2 #
            // #       |---#
            // #       | 3 #
            // #############
            // X, Y, W, H

            viewManager_.push_back(ivec4(leftWindow3R1LX, 2 * smallWindowHeight + extra1 + extra2,
                                         dim.x - leftWindow3R1LX, smallWindowHeight));
            viewManager_.push_back(ivec4(leftWindow3R1LX, smallWindowHeight + extra1,
                                         dim.x - leftWindow3R1LX, smallWindowHeight + extra2));
            viewManager_.push_back(
                ivec4(leftWindow3R1LX, 0, dim.x - leftWindow3R1LX, smallWindowHeight + extra1));
            viewManager_.push_back(ivec4(0, 0, leftWindow3R1LX, dim.y));
            break;
        case Layout::HorizontalSplitMultiple:

            // #########
            // #   1   #
            // #-------#
            // #   2   #
            // #-------#
            // #  ...  #
            // #-------#
            // #   N   #
            // #########
            // X, Y, W, H

            for (auto i = 0; i < std::max(1, portCount); i++) {
                const auto height = (i < extraPixelsH) ? heightMultiple + 1 : heightMultiple;
                viewManager_.push_back(ivec4(0, startH, dim.x, height));
                startH += height;
            }
            break;
        case Layout::VerticalSplitMultiple:

            // #################
            // #   |   #   |   #
            // # 1 | 2 # . | N #
            // #   |   #   |   #
            // #################
            // X, Y, W, H

            for (auto i = 0; i < std::max(1, portCount); i++) {
                const auto width = (i < extraPixelsW) ? widthMultiple + 1 : widthMultiple;
                viewManager_.push_back(ivec4(startW, 0, width, dim.y));
                startW += width;
            }
            break;
        case Layout::Single:
        default:             viewManager_.push_back(ivec4(0, 0, dim.x, dim.y));
    }

    currentDim_ = dim;
    currentLayout_ = layout_.get();

    isReady_.update();
}

}  // namespace inviwo
