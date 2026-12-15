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

#include <inviwo/core/metadata/processormetadata.h>
#include <inviwo/core/ports/imageport.h>
#include <inviwo/core/processors/processor.h>
#include <inviwo/core/properties/buttonproperty.h>
#include <inviwo/core/properties/compositeproperty.h>
#include <inviwo/core/properties/optionproperty.h>
#include <inviwo/core/properties/ordinalproperty.h>
#include <inviwo/core/util/glmvec.h>
#include <modules/base/properties/splitterproperty.h>
#include <modules/base/viewmanager.h>

#include <algorithm>
#include <cstdint>
#include <functional>
#include <memory>
#include <ranges>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

namespace inviwo {
class Deserializer;
class Event;

namespace layout {
enum class Arrangement : std::uint8_t { Row, Column, Grid };
enum class Rounding : std::uint8_t { Extents, Edges };
enum class InputMode : std::uint8_t { Multi, Sequence };

enum class Sorting : std::uint8_t {
    ConnectionOrder,
    ProcessorIdentifier,
    ProcessorDisplayName,
    ProcessorXPosition
};

using View = ViewManager::View;

struct IVW_MODULE_BASE_API MultiInput : ProcessorMetaDataObserver {
    explicit MultiInput(std::function<void(bool)> update,
                        std::function<const std::vector<View>&()> views,
                        OutportDeterminesSize sizeMode = OutportDeterminesSize::No);

    void addPorts(Processor* p);
    void removePorts(Processor* p);
    size_t size() const;
    const std::vector<std::shared_ptr<const Image>>& getData();
    void propagateSizes();
    void propagateEvent(Event* event, size_t index);
    void propagateEvent(Event* event, Processor* p, Outport* source);
    size_t indexOf(Outport* to) const;
    bool updateLabels(std::vector<std::string>& labels, std::string_view format) const;
    void setSorting(Sorting sortOrder);

private:
    virtual void onProcessorMetaDataPositionChange() override;

    void sortInputChanged();

    void sort();

    std::function<void(bool)> update;
    std::function<const std::vector<View>&()> views;

    Sorting sortOrder;
    ImageMultiInport inport;
    std::vector<Outport*> outports;
    std::vector<std::shared_ptr<const Image>> data;
    std::vector<Processor::NameDispatcherHandle> callbacks;
};

struct IVW_MODULE_BASE_API SequenceInput {
    explicit SequenceInput(std::function<void(bool)> update,
                           std::function<const std::vector<View>&()> views);

    void addPorts(Processor* p);
    void removePorts(Processor* p);
    size_t size() const;
    const std::vector<std::shared_ptr<const Image>>& getData();
    void propagateSizes();
    void propagateEvent(Event* event, size_t index);
    void propagateEvent(Event* event, Processor* p, Outport* source);
    static size_t indexOf(Outport*);
    bool updateLabels(std::vector<std::string>& labels, std::string_view format) const;
    void setSorting(Sorting sortOrder);

private:
    std::function<void(bool)> update;
    std::function<const std::vector<View>&()> views;

    DataInport<DataSequence<Image>> inport;
    std::vector<std::shared_ptr<const Image>> data;
};

struct IVW_MODULE_BASE_API Input {
    explicit Input(const std::function<void(bool)>& update,
                   const std::function<const std::vector<View>&()>& views,
                   OutportDeterminesSize sizeMode = OutportDeterminesSize::No);

    void addPorts(Processor* p);
    void removePorts(Processor* p);
    size_t size() const;
    const std::vector<std::shared_ptr<const Image>>& getData();
    void propagateSizes();
    void propagateEvent(Event* event, size_t index);
    void propagateEvent(Event* event, Processor* p, Outport* source);
    size_t indexOf(Outport* to) const;
    bool updateLabels(std::vector<std::string>& labels, std::string_view format) const;
    void setSorting(Sorting sortOrder);

    void setMode(Processor* p, InputMode mode, const std::function<void(bool)>& update,
                 const std::function<const std::vector<View>&()>& views);

private:
    OutportDeterminesSize sizeMode_;
    std::variant<MultiInput, SequenceInput> input_;
};

struct IVW_MODULE_BASE_API SplitterPositions {
private:
    static constexpr auto toFloat = [](const Property* prop) {
        // NOLINTNEXTLINE(cppcoreguidelines-pro-type-static-cast-downcast)
        return static_cast<const DoubleProperty*>(prop);
    };
    static constexpr auto getter = [](const DoubleProperty* prop) { return prop->get(); };

    using SplitsView = decltype(std::declval<const CompositeProperty&>() |
                                std::views::take(std::declval<size_t>()) |
                                std::views::transform(toFloat) | std::views::transform(getter));

public:
    SplitterPositions(std::string_view identifier, std::string_view displayName,
                      std::function<void()> onChange, std::function<double()> minSize);

    SplitsView splits() const {
        return splitters_ | std::views::take(nSplitters_) | std::views::transform(toFloat) |
               std::views::transform(getter);
    }

    double position(size_t i) const { return i >= size() ? 1.0 : get(i)->get(); }
    DoubleProperty* get(size_t i) {
        // NOLINTNEXTLINE(cppcoreguidelines-pro-type-static-cast-downcast)
        return static_cast<DoubleProperty*>(splitters_[i]);
    }
    const DoubleProperty* get(size_t i) const {
        // NOLINTNEXTLINE(cppcoreguidelines-pro-type-static-cast-downcast)
        return static_cast<const DoubleProperty*>(splitters_[i]);
    }
    void set(size_t i, double pos) {
        if (i < size()) get(i)->set(std::clamp(pos, 0.0, 1.0));
    }
    size_t size() const { return nSplitters_; }

    void enforceOrder(size_t changedIndex);
    bool updateSize(size_t newSize);
    void spaceEvenly();
    void deserialized();

    CompositeProperty splitters_;

private:
    size_t nSplitters_;
    std::function<void()> onChange_;
    std::function<double()> minSize_;
    bool isEnforcing_;
};

}  // namespace layout

/** Shared input ordering, view bounds and interaction for row, column and grid layouts. */
class IVW_MODULE_BASE_API ColumnRowLayoutBase : public Processor {
public:
    void propagateEvent(Event* event, Outport* source) override;
    void deserialize(Deserializer& d) override;
    bool isConnectionActive(Inport* from, Outport* to) const override;

protected:
    ColumnRowLayoutBase(layout::Arrangement arrangement, layout::Rounding rounding,
                        OutportDeterminesSize sizeMode);

    virtual ivec2 getGrid(size_t inputs) const;
    const std::vector<std::shared_ptr<const Image>>& images();
    const ViewManager::ViewList& views() const { return viewManager_.getViews(); }

    layout::Input input_;
    ImageOutport outport_;

private:
    void updateSplitters(bool connect);
    void calculateViews(ivec2 imgSize);
    void splittersChanged();

    layout::Arrangement arrangement_;
    layout::Rounding rounding_;
    ViewManager viewManager_;
    OptionProperty<layout::InputMode> inputMode_;
    OptionProperty<layout::Sorting> sorting_;

protected:
    SplitterProperty splitterSettings_;
    IntProperty minWidth_;
    layout::SplitterPositions horizontalSplitters_;
    layout::SplitterPositions verticalSplitters_;

private:
    ButtonProperty splitEvenly_;
    ivec2 currentDim_{1};
    bool deserialized_ = false;
};

}  // namespace inviwo
