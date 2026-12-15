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

#include <modules/base/processors/columnrowlayoutbase.h>

#include <inviwo/core/interaction/events/event.h>
#include <inviwo/core/interaction/events/resizeevent.h>
#include <inviwo/core/network/networklock.h>
#include <inviwo/core/ports/outport.h>
#include <inviwo/core/processors/processorutils.h>
#include <inviwo/core/properties/constraintbehavior.h>
#include <inviwo/core/properties/invalidationlevel.h>
#include <inviwo/core/properties/propertysemantics.h>
#include <inviwo/core/util/exception.h>
#include <inviwo/core/util/raiiutils.h>
#include <inviwo/core/util/rendercontext.h>
#include <inviwo/core/util/stdextensions.h>
#include <inviwo/core/util/stringconversion.h>

#include <cmath>
#include <fmt/format.h>
#include <glm/common.hpp>

namespace inviwo {
namespace layout {

MultiInput::MultiInput(std::function<void(bool)> aUpdate,
                       std::function<const std::vector<View>&()> aViews,
                       OutportDeterminesSize sizeMode)
    : update{std::move(aUpdate)}
    , views{std::move(aViews)}
    , sortOrder{Sorting::ConnectionOrder}
    , inport("inport", {}, sizeMode)
    , outports{}
    , data{}
    , callbacks{} {
    inport.setIsReadyUpdater([this]() {
        return inport.isConnected() &&
               std::ranges::any_of(std::views::zip(outports, views()), [](auto item) {
                   auto [port, view] = item;
                   return !view.empty() && port->isReady();
               });
    });

    inport.onConnect([this]() {
        setSorting(sortOrder);
        update(true);
    });
    inport.onDisconnect([this]() {
        setSorting(sortOrder);
        update(false);
    });
}

void MultiInput::addPorts(Processor* p) { p->addPort(inport); }
void MultiInput::removePorts(Processor* p) { p->removePort(&inport); }

size_t MultiInput::size() const { return outports.size(); }

void MultiInput::setSorting(Sorting sSortOrder) {
    sortOrder = sSortOrder;
    sort();

    removeObservations();
    callbacks.clear();

    switch (sortOrder) {
        case Sorting::ConnectionOrder:
            // No additional action needed
            break;
        case Sorting::ProcessorIdentifier:
            for (const auto* port : outports) {
                callbacks.emplace_back(port->getProcessor()->onIdentifierChange(
                    [this](std::string_view, std::string_view) { sortInputChanged(); }));
            }
            break;
        case Sorting::ProcessorDisplayName:
            for (const auto* port : outports) {
                callbacks.emplace_back(port->getProcessor()->onDisplayNameChange(
                    [this](std::string_view, std::string_view) { sortInputChanged(); }));
            }
            break;

        case Sorting::ProcessorXPosition:
            for (const auto* port : outports) {
                util::getMetaData(port->getProcessor())->addObserver(this);
            }
            break;
        default: break;
    }
}

void MultiInput::sortInputChanged() {
    const NetworkLock lock{inport.getProcessor()};
    sort();
    inport.readyUpdate();
    rendercontext::activateDefault();
    propagateSizes();
    inport.getProcessor()->invalidate(InvalidationLevel::InvalidOutput);
}

void MultiInput::onProcessorMetaDataPositionChange() { sortInputChanged(); }

void MultiInput::sort() {
    outports.assign_range(inport.getConnectedOutports());

    switch (sortOrder) {
        case Sorting::ConnectionOrder:
            // No additional sorting needed
            break;
        case Sorting::ProcessorIdentifier:
            std::ranges::stable_sort(outports, std::ranges::less{},
                                     [](Outport* p) { return p->getProcessor()->getIdentifier(); });
            break;
        case Sorting::ProcessorDisplayName:
            std::ranges::stable_sort(outports, std::ranges::less{}, [](Outport* p) {
                return p->getProcessor()->getDisplayName();
            });
            break;

        case Sorting::ProcessorXPosition:
            std::ranges::stable_sort(outports, std::ranges::less{}, [](Outport* p) {
                return util::getPosition(p->getProcessor()).x;
            });
            break;
        default: break;
    }
}

const std::vector<std::shared_ptr<const Image>>& MultiInput::getData() {
    data.clear();

    for (auto&& [view, outport] : std::views::zip(views(), outports)) {
        if (!view.empty() && outport->isReady()) {
            // NOLINTNEXTLINE(cppcoreguidelines-pro-type-static-cast-downcast)
            auto* source = static_cast<ImageOutport*>(outport);
            data.push_back(inport.isOutportDeterminingSize() ? source->getData()
                                                             : source->getDataForPort(&inport));
        } else {
            data.emplace_back(nullptr);
        }
    }
    return data;
}

void MultiInput::propagateSizes() {
    for (auto&& [view, outport] : std::views::zip(views(), outports)) {
        // Propagate a 1x1 size to "non-active" ports, to ensure that we don't leave a "large"
        // entry in requestedDimensions_ in the ImageOutport.
        ResizeEvent e{view.empty() ? size2_t{1, 1} : size2_t{view.size}};
        inport.propagateEvent(&e, outport);
    }
}

void MultiInput::propagateEvent(Event* event, size_t index) {
    if (index < outports.size()) {
        inport.propagateEvent(event, outports[index]);
    }
}

void MultiInput::propagateEvent(Event* event, Processor* p, Outport* source) {
    if (event->shouldPropagateTo(&inport, p, source)) {
        inport.propagateEvent(event);
    }
}

size_t MultiInput::indexOf(Outport* to) const {
    const auto portIt = std::ranges::find(outports, to);
    return static_cast<size_t>(std::ranges::distance(outports.begin(), portIt));
}

bool MultiInput::updateLabels(std::vector<std::string>& labels, std::string_view format) const {
    bool modified = false;

    if (labels.size() != size()) {
        labels.resize(size());
        modified |= true;
    }
    try {
        StrBuffer buff;
        for (auto&& [outport, label, i] : std::views::zip(outports, labels, std::views::iota(1))) {
            if (outport && outport->getProcessor()) {
                buff.replace(fmt::runtime(format),
                             fmt::arg("id", outport->getProcessor()->getIdentifier()),
                             fmt::arg("name", outport->getProcessor()->getDisplayName()),
                             fmt::arg("index", i));

                if (label != buff.view()) {
                    label = buff.view();
                    modified |= true;
                }
            }
        }
    } catch (const fmt::format_error&) {
        throw Exception{SourceContext{},
                        "Invalid format string {}, only 'id', 'name', and 'index' are supported",
                        format};
    }

    return modified;
}

SequenceInput::SequenceInput(std::function<void(bool)> aUpdate,
                             std::function<const std::vector<View>&()> aViews)
    : update{std::move(aUpdate)}, views{std::move(aViews)}, inport("inport") {
    inport.setIsReadyUpdater([this]() {
        return (inport.isConnected() && util::all_of(inport.getConnectedOutports(),
                                                     [](Outport* p) { return p->isReady(); }));
    });

    inport.onChange([this]() { update(true); });
    inport.onConnect([this]() { update(true); });
    inport.onDisconnect([this]() { update(false); });
}

void SequenceInput::addPorts(Processor* p) { p->addPort(inport); }
void SequenceInput::removePorts(Processor* p) { p->removePort(&inport); }

size_t SequenceInput::size() const {
    if (const auto input = inport.getData()) {
        return input->size();
    }
    return 0;
}

void SequenceInput::setSorting(Sorting) {}

const std::vector<std::shared_ptr<const Image>>& SequenceInput::getData() {
    data.clear();
    if (const auto seq = inport.getData()) {
        data.insert(data.end(), seq->begin(), seq->end());
    }
    return data;
}

void SequenceInput::propagateSizes() {
    const auto max = std::ranges::fold_left(
        views() | std::views::transform([](const auto& v) { return v.size; }), ivec2{1, 1},
        [](const ivec2& a, const ivec2& b) { return glm::max(a, b); });

    ResizeEvent e{max};
    inport.propagateEvent(&e, inport.getConnectedOutport());
}

void SequenceInput::propagateEvent(Event* event, size_t index) {
    if (index < size()) {
        inport.propagateEvent(event, inport.getConnectedOutport());
    }
}

void SequenceInput::propagateEvent(Event* event, Processor* p, Outport* source) {
    if (event->shouldPropagateTo(&inport, p, source)) {
        inport.propagateEvent(event);
    }
}

size_t SequenceInput::indexOf(Outport*) { return 0; }

bool SequenceInput::updateLabels(std::vector<std::string>& labels, std::string_view format) const {
    bool modified = false;

    if (const auto seq = inport.getData()) {
        if (labels.size() != seq->size()) {
            labels.resize(seq->size());
            modified |= true;
        }
        try {
            StrBuffer buff;
            for (auto&& [i, label] :
                 std::views::zip(std::views::iota(1ul, seq->size() + 1), labels)) {

                buff.replace(fmt::runtime(format), fmt::arg("index", i));
                if (label != buff.view()) {
                    label = buff;
                    modified |= true;
                }
            }
        } catch (const fmt::format_error&) {
            throw Exception{SourceContext{}, "Invalid format string {}, only 'index' is supported",
                            format};
        }
    } else {
        modified = !labels.empty();
        labels.clear();
    }

    return modified;
}

Input::Input(const std::function<void(bool)>& update,
             const std::function<const std::vector<View>&()>& views, OutportDeterminesSize sizeMode)
    : sizeMode_{sizeMode}, input_{std::in_place_type_t<MultiInput>{}, update, views, sizeMode} {}

void Input::addPorts(Processor* p) {
    std::visit([&](auto& i) { i.addPorts(p); }, input_);
}
void Input::removePorts(Processor* p) {
    std::visit([&](auto& i) { i.removePorts(p); }, input_);
}

size_t Input::size() const {
    return std::visit([](auto& i) { return i.size(); }, input_);
}

const std::vector<std::shared_ptr<const Image>>& Input::getData() {
    return std::visit([&](auto& i) -> decltype(auto) { return i.getData(); }, input_);
}

void Input::propagateSizes() {
    std::visit([&](auto& i) { i.propagateSizes(); }, input_);
}

void Input::propagateEvent(Event* event, size_t index) {
    std::visit([&](auto& i) { i.propagateEvent(event, index); }, input_);
}

void Input::propagateEvent(Event* event, Processor* p, Outport* source) {
    std::visit([&](auto& i) { i.propagateEvent(event, p, source); }, input_);
}

size_t Input::indexOf(Outport* to) const {
    return std::visit([&](auto& i) { return i.indexOf(to); }, input_);
}

bool Input::updateLabels(std::vector<std::string>& labels, std::string_view format) const {
    return std::visit([&](auto& i) { return i.updateLabels(labels, format); }, input_);
}

void Input::setSorting(Sorting sortOrder) {
    std::visit([&](auto& i) { i.setSorting(sortOrder); }, input_);
}

void Input::setMode(Processor* p, InputMode mode, const std::function<void(bool)>& update,
                    const std::function<const std::vector<View>&()>& views) {
    if (input_.index() == static_cast<size_t>(mode)) return;

    removePorts(p);
    switch (mode) {
        case InputMode::Multi:    input_.emplace<MultiInput>(update, views, sizeMode_); break;
        case InputMode::Sequence: input_.emplace<SequenceInput>(update, views); break;
    }
    addPorts(p);
}

SplitterPositions::SplitterPositions(std::string_view identifier, std::string_view displayName,
                                     std::function<void()> onChange,
                                     std::function<double()> minSize)
    : splitters_{identifier, displayName}
    , nSplitters_{0}
    , onChange_{std::move(onChange)}
    , minSize_{std::move(minSize)}
    , isEnforcing_{false} {}

void SplitterPositions::enforceOrder(size_t changedIndex) {
    if (isEnforcing_) return;
    if (nSplitters_ == 0) {
        onChange_();
        return;
    }
    if (changedIndex >= nSplitters_) {
        onChange_();
        return;
    }

    const util::KeepTrueWhileInScope enforce{&isEnforcing_};
    const NetworkLock lock(&splitters_);
    const auto minSize = minSize_();

    // push everything to the left if necessary
    double sliderPos = position(changedIndex);
    for (const auto i : std::views::iota(0uz, changedIndex) | std::views::reverse) {
        if (position(i) + minSize >= sliderPos) {
            set(i, sliderPos - minSize);
        }
        sliderPos = position(i);
    }

    // push everything to the right if necessary
    sliderPos = position(changedIndex);
    for (const auto i : std::views::iota(changedIndex + 1, nSplitters_)) {
        if (sliderPos >= position(i) - minSize) {
            set(i, sliderPos + minSize);
        }
        sliderPos = position(i);
    }
    onChange_();
}

bool SplitterPositions::updateSize(size_t newSize) {
    const util::KeepTrueWhileInScope enforce{&isEnforcing_};
    const NetworkLock lock(&splitters_);

    if (nSplitters_ == newSize) return false;

    for (size_t i = 0; i < newSize; ++i) {
        if (splitters_.size() <= i) {
            auto prop = std::make_unique<DoubleProperty>(
                fmt::format("splitter{}", i), fmt::format("Splitter {}", i + 1),
                OrdinalPropertyState<double>{
                    .value = static_cast<double>(i + 1) / static_cast<double>(newSize + 1),
                    .min = 0.0,
                    .minConstraint = ConstraintBehavior::Immutable,
                    .max = 1.0,
                    .maxConstraint = ConstraintBehavior::Immutable,
                    .increment = 0.001,
                    .invalidationLevel = InvalidationLevel::InvalidOutput});
            prop->onChange([i, this]() { enforceOrder(i); });
            splitters_.addProperty(std::move(prop));
        }
        get(i)->setVisible(true);
    }
    for (size_t i = newSize; i < splitters_.size(); i++) {
        get(i)->setVisible(false);
    }
    nSplitters_ = newSize;
    return true;
}

void SplitterPositions::spaceEvenly() {
    const util::KeepTrueWhileInScope enforce{&isEnforcing_};
    const NetworkLock lock(&splitters_);
    for (size_t i = 0; i < size(); i++) {
        set(i, static_cast<double>(i + 1) / static_cast<double>(size() + 1));
    }
}

void SplitterPositions::deserialized() {
    nSplitters_ = 0;
    for (size_t i = 0; i < splitters_.size(); i++) {
        if (splitters_[i]->getVisible()) ++nSplitters_;
        splitters_[i]->onChange([i, this]() { enforceOrder(i); });
    }
}

}  // namespace layout

ColumnRowLayoutBase::ColumnRowLayoutBase(layout::Arrangement arrangement, layout::Rounding rounding,
                                         OutportDeterminesSize sizeMode)
    : input_([this](bool connect) { updateSplitters(connect); },
             [this]() -> const auto& { return views(); }, sizeMode)
    , outport_("outport")
    , arrangement_{arrangement}
    , rounding_{rounding}
    , inputMode_("inputMode", "Input Mode",
                 "Select the input Mode, either a multi inport or a sequence inport"_help,
                 {{"multi", "Multi", layout::InputMode::Multi},
                  {"sequence", "Sequence", layout::InputMode::Sequence}},
                 0)
    , sorting_{"sorting",
               "Input Sorting",
               "Select the ordering of the inputs"_help,
               {{"connectionOrder", "Connection Order", layout::Sorting::ConnectionOrder},
                {"processorIdentifier", "Processor Identifier",
                 layout::Sorting::ProcessorIdentifier},
                {"processorDisplayName", "Processor Display Name",
                 layout::Sorting::ProcessorDisplayName},
                {"processorXPosition", "Processor X Position",
                 layout::Sorting::ProcessorXPosition}},
               0}
    , splitterSettings_("splitterSettings", "Style", true, splitter::Style::Line,
                        vec4(0.27f, 0.3f, 0.31f, 1.0f), vec4(0.1f, 0.1f, 0.12f, 1.0f))
    , minWidth_("minWidth", "Minimum Width (px)", 10, 0, 4096, 1, InvalidationLevel::InvalidOutput,
                PropertySemantics::SpinBox)
    , horizontalSplitters_(
          "horizontalSplitters", "Horizontal Splits", [this]() { splittersChanged(); },
          [this]() { return static_cast<double>(minWidth_.get()) / std::max(1, currentDim_.y); })
    , verticalSplitters_(
          "verticalSplitters", "Vertical Splits", [this]() { splittersChanged(); },
          [this]() { return static_cast<double>(minWidth_.get()) / std::max(1, currentDim_.x); })
    , splitEvenly_{"splitEvenly", "Split Evenly", [this]() {
                       const NetworkLock lock(this);
                       horizontalSplitters_.spaceEvenly();
                       verticalSplitters_.spaceEvenly();
                       splittersChanged();
                   }} {
    input_.addPorts(this);
    addPort(outport_);

    splitterSettings_.setCollapsed(true);
    splitterSettings_.width_.set(4.0f);
    splitterSettings_.triSize_.set(0.0f);
    splitterSettings_.setCurrentStateAsDefault();

    addProperties(inputMode_, sorting_, splitterSettings_, minWidth_,
                  horizontalSplitters_.splitters_, verticalSplitters_.splitters_, splitEvenly_);

    inputMode_.onChange([this]() {
        input_.setMode(
            this, inputMode_.get(), [this](bool connect) { updateSplitters(connect); },
            [this]() -> const auto& { return views(); });
        sorting_.setVisible(inputMode_.get() == layout::InputMode::Multi);
        input_.setSorting(sorting_.get());
        updateSplitters(false);
    });
    sorting_.onChange([this]() {
        input_.setSorting(sorting_.get());
        splittersChanged();
    });
}

const std::vector<std::shared_ptr<const Image>>& ColumnRowLayoutBase::images() {
    const ivec2 dim{outport_.getDimensions()};
    if (views().empty() || currentDim_ != dim) {
        currentDim_ = dim;
        calculateViews(dim);
    }
    deserialized_ = false;
    return input_.getData();
}

void ColumnRowLayoutBase::propagateEvent(Event* event, Outport* source) {
    if (!event->markAsVisited(this)) return;
    invokeEvent(event);
    if (event->hasBeenUsed()) return;

    if (const auto* resizeEvent = event->getAs<ResizeEvent>()) {
        currentDim_ = resizeEvent->size();
        calculateViews(currentDim_);
        input_.propagateSizes();
    } else {
        const auto propagated = viewManager_.propagateEvent(
            event, [this](Event* local, size_t i) { input_.propagateEvent(local, i); });
        if (!propagated) input_.propagateEvent(event, this, source);
    }
}

bool ColumnRowLayoutBase::isConnectionActive(Inport*, Outport* to) const {
    // A sequence supplies all its cells through the same connection.
    if (inputMode_.get() == layout::InputMode::Sequence) return true;
    const auto id = input_.indexOf(to);
    return id < views().size() && !views()[id].empty();
}

void ColumnRowLayoutBase::deserialize(Deserializer& d) {
    deserialized_ = true;
    Processor::deserialize(d);
    horizontalSplitters_.deserialized();
    verticalSplitters_.deserialized();
    // Keep saved positions while the network reconnects its ports. A workspace
    // without saved dividers should grow evenly just like a newly created layout.
    deserialized_ = horizontalSplitters_.size() != 0 || verticalSplitters_.size() != 0;
}

ivec2 ColumnRowLayoutBase::getGrid(size_t inputs) const {
    if (arrangement_ == layout::Arrangement::Row) return {inputs, 1};
    if (arrangement_ == layout::Arrangement::Column) return {1, inputs};
    const auto side = static_cast<int>(std::ceil(std::sqrt(inputs)));
    return {side, side};
}

void ColumnRowLayoutBase::updateSplitters(bool connect) {
    const NetworkLock lock(this);
    const auto grid = getGrid(std::max(1uz, input_.size()));
    const bool newColumns = verticalSplitters_.updateSize(grid.x - 1uz);
    const bool newRows = horizontalSplitters_.updateSize(grid.y - 1uz);

    if ((newColumns || newRows) && !deserialized_ && connect) {
        horizontalSplitters_.spaceEvenly();
        verticalSplitters_.spaceEvenly();
    }
    if (newColumns || newRows || inputMode_.get() == layout::InputMode::Multi) splittersChanged();
}

void ColumnRowLayoutBase::calculateViews(ivec2 imgSize) {
    const auto inactive =
        views() | std::views::transform(&layout::View::empty) | std::ranges::to<std::vector>();
    viewManager_.clear();

    // GL workspaces depend on the original independently rounded sizes for
    // e.g. text placement. WebGPU requires every scissor to fit the target,
    // so derive adjacent widths and heights from the same rounded edges.
    const auto dims = dvec2{imgSize};
    double left = 0.0;
    for (size_t x = 0; x <= verticalSplitters_.size(); ++x) {
        const auto right = verticalSplitters_.position(x);
        double top = 1.0;
        for (size_t y = 0; y <= horizontalSplitters_.size(); ++y) {
            const auto bottom = 1.0 - horizontalSplitters_.position(y);
            const dvec2 begin{left, bottom};
            const dvec2 end{right, top};
            const ivec2 origin{glm::round(dims * begin)};
            const auto extent = rounding_ == layout::Rounding::Extents
                                    ? ivec2{glm::round(dims * (end - begin))}
                                    : ivec2{glm::round(dims * end)} - origin;
            viewManager_.push_back({origin, extent});
            top = bottom;
        }
        left = right;
    }

    for (auto* port : getInports()) port->readyUpdate();
    if (!std::ranges::equal(views() | std::views::transform(&layout::View::empty), inactive)) {
        notifyObserversActiveConnectionsChange(this);
    }
}

void ColumnRowLayoutBase::splittersChanged() {
    const NetworkLock lock(this);
    rendercontext::activateDefault();
    ResizeEvent e(currentDim_);
    propagateEvent(&e, &outport_);
}

}  // namespace inviwo
