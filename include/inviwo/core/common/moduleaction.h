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

#pragma once

#include <inviwo/core/common/inviwocoredefine.h>

#include <inviwo/core/properties/property.h>
#include <inviwo/core/ports/port.h>
#include <inviwo/core/processors/processor.h>
#include <inviwo/core/processors/processorwidget.h>
#include <inviwo/core/network/processornetwork.h>

#include <cstdint>
#include <string>
#include <functional>
#include <memory>
#include <variant>

namespace inviwo {

/**
 * A Module can register ModuleAction with the InviwoApplication. These action will the
 * Be added a some places, for example as property widget context menu options. Network actions
 * are, for example, shown in an "Action" menu in the menu bar of the Inviwo editor.
 */
struct IVW_CORE_API ModuleAction {
    enum class Type : std::uint8_t { Property, Port, Processor, ProcessorWidget, Network };
    enum class State : std::uint8_t { Enabled, Disabled, Unavailable };

    std::string name;
    std::string group;
    std::variant<std::weak_ptr<std::function<void(Property&)>>,
                 std::weak_ptr<std::function<void(Port&)>>,
                 std::weak_ptr<std::function<void(Processor&)>>,
                 std::weak_ptr<std::function<void(ProcessorWidget&)>>,
                 std::weak_ptr<std::function<void(ProcessorNetwork&)>>>
        callback;

    // When omitted, the action is enabled. Unavailable actions are omitted from menus.
    // The callback type must match the action type.
    std::variant<std::monostate, std::function<State(const Property&)>,
                 std::function<State(const Port&)>, std::function<State(const Processor&)>,
                 std::function<State(const ProcessorWidget&)>,
                 std::function<State(const ProcessorNetwork&)>>
        stateCallback;

    constexpr Type type() const { return static_cast<Type>(callback.index()); }
    State state(const Property& object) const { return getState(object); }
    State state(const Port& object) const { return getState(object); }
    State state(const Processor& object) const { return getState(object); }
    State state(const ProcessorWidget& object) const { return getState(object); }
    State state(const ProcessorNetwork& object) const { return getState(object); }
    bool expired() const {
        return std::visit([&](const auto& item) { return item.expired(); }, callback);
    }
    template <Type t>
    auto get() const -> decltype(std::get<static_cast<size_t>(t)>(callback).lock()) {
        if (auto* wPtr = std::get_if<static_cast<size_t>(t)>(&callback)) {
            if (auto funPtr = wPtr->lock()) {
                return funPtr;
            }
        }
        return nullptr;
    }

private:
    template <typename T>
    State getState(const T& object) const {
        if (std::holds_alternative<std::monostate>(stateCallback)) return State::Enabled;
        return std::get<std::function<State(const T&)>>(stateCallback)(object);
    }
};

}  // namespace inviwo
