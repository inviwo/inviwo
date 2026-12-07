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

#include <inviwo/core/ports/outport.h>
#include <inviwo/core/processors/processor.h>
#include <inviwo/core/util/assertion.h>
#include <inviwo/core/util/document.h>
#include <inviwo/core/util/docutils.h>
#include <inviwo/core/util/stringconversion.h>

#include <utility>

namespace inviwo {

Outport::Outport(std::string_view identifier, Document help)
    : Port(identifier, std::move(help))
    , isReady_{false,
               [this](const bool&) {
                   for (auto* inport : connectedInports_) {
                       inport->readyUpdate();
                   }
               },
               // The 'isReady' function that updates the state
               []() {
                   IVW_ASSERT(false, "Must be set by derived class, see for example DataOutPort");
                   return false;
               }}
    , invalidationLevel_(InvalidationLevel::Valid) {}

Outport::~Outport() = default;

bool Outport::isConnected() const { return !connectedInports_.empty(); }

bool Outport::isReady() const { return isReady_; }

bool Outport::isConnectedTo(const Inport* port) const {
    return util::contains(connectedInports_, port);
}

const std::vector<Inport*>& Outport::getConnectedInports() const { return connectedInports_; }

void Outport::invalidate(InvalidationLevel invalidationLevel) {
    invalidationLevel_ = invalidationLevel;
    for (auto* inport : connectedInports_) inport->invalidate(invalidationLevel);
    isReady_.update();
}

void Outport::setValid() {
    invalidationLevel_ = InvalidationLevel::Valid;
    for (auto* inport : connectedInports_) inport->setChanged(true);
    isReady_.update();
}

void Outport::propagateEvent(Event* event, Inport*) { processor_->propagateEvent(event, this); }

const BaseCallBack* Outport::onConnect(std::function<void()> lambda) {
    return onConnectCallback_.addLambdaCallback(std::move(lambda));
}
void Outport::removeOnConnect(const BaseCallBack* callback) { onConnectCallback_.remove(callback); }
const BaseCallBack* Outport::onDisconnect(std::function<void()> lambda) {
    return onDisconnectCallback_.addLambdaCallback(std::move(lambda));
}
void Outport::removeOnDisconnect(const BaseCallBack* callback) {
    onDisconnectCallback_.remove(callback);
}

// Is called exclusively by Inport, which means a connection has been made.
void Outport::connectTo(Inport* inport) {
    util::push_back_unique(connectedInports_, inport);
    onConnectCallback_.invokeAll();
}

// Is called exclusively by Inport, which means a connection has been removed.
void Outport::disconnectFrom(Inport* inport) {
    std::erase(connectedInports_, inport);
    onDisconnectCallback_.invokeAll();
}

Document Outport::getDefaultPortInfo(const Outport& port, std::string_view portName) {
    using P = Document::PathComponent;
    using H = utildoc::TableBuilder::Header;

    Document doc;
    doc.append("b", portName, {{"class", "name"}});

    if (!port.help_.empty()) {
        doc.append("div", "", {{"class", "help"}}).append(port.help_);
    }

    utildoc::TableBuilder tb(doc.handle(), P::end());
    tb(H("Identifier"), port.getIdentifier());
    tb(H("Class"), port.getClassIdentifier());
    tb(H("Ready"), port.isReady());
    tb(H("Connected"), port.isConnected());
    tb(H("Connections"), port.connectedInports_.size());
    return doc;
}

Document Outport::getDefaultPortInfo(const Outport& port, std::string_view dataName,
                                     std::string_view portName) {

    StrBuffer name;
    name.append("{} {}", util::htmlEncode(dataName), portName);
    return getDefaultPortInfo(port, name.view());
}

}  // namespace inviwo
