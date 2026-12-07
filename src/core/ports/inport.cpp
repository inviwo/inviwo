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

#include <inviwo/core/ports/inport.h>

#include <inviwo/core/interaction/events/event.h>
#include <inviwo/core/ports/outport.h>
#include <inviwo/core/processors/processor.h>
#include <inviwo/core/util/stdextensions.h>
#include <inviwo/core/util/document.h>
#include <inviwo/core/util/docutils.h>
#include <inviwo/core/network/networkutils.h>
#include <inviwo/core/util/stringconversion.h>

#include <utility>

namespace inviwo {

Inport::Inport(std::string_view identifier, Document help)
    : Port(identifier, std::move(help))
    , isReady_{false, [](const bool& /*isReady*/) {},
               [this]() {
                   return (isConnected() &&
                           std::ranges::all_of(getConnectedOutports(),
                                               [](Outport* p) { return p->isReady(); }));
               }}
    , isOptional_(
          false, [](const bool& /*isOptional*/) {}, []() { return false; })
    , changed_(false) {}

Inport::~Inport() = default;

bool Inport::isConnected() const { return getNumberOfConnections() > 0; }

Outport* Inport::getConnectedOutport() const { return getConnectedOutport(0); }

bool Inport::isReady() const { return isReady_; }

void Inport::readyUpdate() { isReady_.update(); }

bool Inport::isOptional() const { return isOptional_; }

void Inport::setOptional(bool optional) {
    isOptional_.setUpdate([optional]() { return optional; });
}

void Inport::invalidate(InvalidationLevel invalidationLevel) {
    if (processor_) processor_->invalidate(invalidationLevel);
}

void Inport::setChanged(bool changed) { changed_ = changed; }

bool Inport::isChanged() const { return changed_; }

void Inport::propagateEvent(Event* event, Outport* target) {
    if (target) {
        target->propagateEvent(event, this);
    } else {
        bool used = event->hasBeenUsed();
        for (auto* outport : getConnectedOutports()) {
            outport->propagateEvent(event, this);
            used |= event->markAsUnused();
        }
        event->setUsed(used);
    }
}

void Inport::doConnectTo(Outport* outport) {
    outport->connectTo(this);  // add this to the outport.
    setChanged(true);          // mark that we should call onChange.
    isReady_.update();
    onConnectCallback_.invokeAll();
    onConnectDispatcher_.invoke(outport);
    invalidate(InvalidationLevel::InvalidOutput);
}

void Inport::doDisconnectFrom(Outport* outport) {
    outport->disconnectFrom(this);  // remove this from outport.
    setChanged(true);               // mark that we should call onChange.
    isReady_.update();
    onDisconnectCallback_.invokeAll();
    onDisconnectDispatcher_.invoke(outport);
    invalidate(InvalidationLevel::InvalidOutput);
}

bool Inport::isConnectedTo(const Outport* outport) const {
    return std::ranges::contains(getConnectedOutports(), outport);
}

void Inport::callOnChangeIfChanged() const {
    if (isChanged()) {
        onChangeCallback_.invokeAll();
    }
}

const BaseCallBack* Inport::onChange(std::function<void()> lambda) {
    return onChangeCallback_.addLambdaCallback(std::move(lambda));
}

std::shared_ptr<std::function<void()>> Inport::onChangeScoped(std::function<void()> lambda) {
    return onChangeCallback_.addLambdaCallbackRaii(std::move(lambda));
}

void Inport::removeOnChange(const BaseCallBack* callback) { onChangeCallback_.remove(callback); }

const BaseCallBack* Inport::onConnect(std::function<void()> lambda) {
    return onConnectCallback_.addLambdaCallback(std::move(lambda));
}
void Inport::removeOnConnect(const BaseCallBack* callback) { onConnectCallback_.remove(callback); }

const BaseCallBack* Inport::onDisconnect(std::function<void()> lambda) {
    return onDisconnectCallback_.addLambdaCallback(std::move(lambda));
}
void Inport::removeOnDisconnect(const BaseCallBack* callback) {
    onDisconnectCallback_.remove(callback);
}

std::shared_ptr<std::function<void()>> Inport::onConnectScoped(std::function<void()> lambda) {
    return onConnectCallback_.addLambdaCallbackRaii(std::move(lambda));
}
std::shared_ptr<std::function<void()>> Inport::onDisconnectScoped(std::function<void()> lambda) {
    return onDisconnectCallback_.addLambdaCallbackRaii(std::move(lambda));
}

std::shared_ptr<std::function<void(Outport*)>> Inport::onConnectScoped(
    std::function<void(Outport*)> lambda) {
    return onConnectDispatcher_.add(std::move(lambda));
}
std::shared_ptr<std::function<void(Outport*)>> Inport::onDisconnectScoped(
    std::function<void(Outport*)> lambda) {
    return onDisconnectDispatcher_.add(std::move(lambda));
}

void Inport::setIsReadyUpdater(std::function<bool()> updater) {
    isReady_.setUpdate(std::move(updater));
}

bool Inport::circularConnection(const Port* port) const {
    // Check for circular depends.
    const auto pd = util::getPredecessors(port->getProcessor());
    return pd.contains(getProcessor());
}

Document Inport::getDefaultPortInfo(const Inport& port, std::string_view portName) {
    Document doc;
    using P = Document::PathComponent;
    using H = utildoc::TableBuilder::Header;
    doc.append("b", portName, {{"class", "name"}});

    if (!port.help_.empty()) {
        doc.append("div", "", {{"class", "help"}}).append(port.help_);
    }

    utildoc::TableBuilder tb(doc.handle(), P::end());
    tb(H("Identifier"), port.getIdentifier());
    tb(H("Class"), port.getClassIdentifier());
    tb(H("Ready"), port.isReady());
    tb(H("Connected"), port.isConnected());

    tb(H("Connections"),
       fmt::format("{} ({})", port.getNumberOfConnections(), port.getMaxNumberOfConnections()));
    tb(H("Optional"), port.isOptional());
    return doc;
}

Document Inport::getDefaultPortInfo(const Inport& port, std::string_view dataName,
                            std::string_view portName) {
    StrBuffer name;
    name.append("{} {}", util::htmlEncode(dataName), portName);
    return getDefaultPortInfo(port, name.view());
}

}  // namespace inviwo
