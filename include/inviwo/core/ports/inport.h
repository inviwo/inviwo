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
#include <inviwo/core/ports/port.h>
#include <inviwo/core/properties/invalidationlevel.h>
#include <inviwo/core/util/callback.h>
#include <inviwo/core/util/statecoordinator.h>

#include <vector>
#include <string>
#include <functional>
#include <ranges>

namespace inviwo {

class Outport;
class Processor;
class ProcessorNetwork;
class ProcessorNetworkEvaluator;
class Event;

/** @class Inport
 * @brief Abstract base class for all inports
 * An Inport can be connected to an Outport.
 * The approved connection can be determined by the canConnectTo function.
 */
class IVW_CORE_API Inport : public Port {
public:
    friend class Outport;
    friend class Processor;
    friend class ProcessorNetwork;
    friend class ProcessorNetworkEvaluator;

    Inport(const Inport&) = delete;
    Inport(Inport&&) = delete;
    Inport& operator=(const Inport&) = delete;
    Inport& operator=(Inport&&) = delete;
    virtual ~Inport();

    virtual bool isConnected() const override;

    /**
     * An inport is ready when it is connected, and it's outports are ready.
     * @see Outport::isReady
     */
    virtual bool isReady() const override;

    /**
     * An inport can be set optional, in which case the processor will by default be ready even if
     * no outport is connected. This means that an optional inport may not have any connected
     * outports when evaluating the ProcessorNetwork, i.e. when Processor::process() is called.
     * Hence one needs to check manually that the port isReady before using it.
     * @see isReady
     */
    void setOptional(bool optional);
    bool isOptional() const;

    /**
     * An inport is changed when it has new data, and it's processor has not been processed.
     */
    virtual bool isChanged() const;

    // Called from the processor network to create connections.
    virtual bool canConnectTo(const Port* port) const = 0;
    virtual void connectTo(Outport* outport) = 0;
    virtual void disconnectFrom(Outport* outport) = 0;

    virtual bool isConnectedTo(const Outport* outport) const;
    auto getConnectedOutports() const {
        return std::views::iota(0uz, getNumberOfConnections()) |
               std::views::transform([this](size_t i) { return getConnectedOutport(i); });
    }

    virtual Outport* getConnectedOutport(size_t i) const = 0;
    virtual size_t getMaxNumberOfConnections() const = 0;
    virtual size_t getNumberOfConnections() const = 0;
    Outport* getConnectedOutport() const;

    /**
     * Propagate event upwards towards connected outports, if targets is nullptr, propagate the
     * even to all connected outport, otherwise only to target.
     */
    virtual void propagateEvent(Event* event, Outport* target = nullptr);

    /**
     * The on change call back is invoked before Processor::process after a port has been connected,
     * disconnected, or has changed its validation level. Note it is only called if process is also
     * going to be called.
     */
    const BaseCallBack* onChange(std::function<void()> lambda);
    std::shared_ptr<std::function<void()>> onChangeScoped(std::function<void()> lambda);

    const BaseCallBack* onConnect(std::function<void()> lambda);
    const BaseCallBack* onDisconnect(std::function<void()> lambda);

    std::shared_ptr<std::function<void()>> onConnectScoped(std::function<void()> lambda);
    std::shared_ptr<std::function<void()>> onDisconnectScoped(std::function<void()> lambda);
    std::shared_ptr<std::function<void(Outport*)>> onConnectScoped(
        std::function<void(Outport*)> lambda);
    std::shared_ptr<std::function<void(Outport*)>> onDisconnectScoped(
        std::function<void(Outport*)> lambda);

    void removeOnChange(const BaseCallBack* callback);
    void removeOnConnect(const BaseCallBack* callback);
    void removeOnDisconnect(const BaseCallBack* callback);

    /**
     * Called by the connected outports to let the inport know that their ready status has
     * changed.
     */
    void readyUpdate();
    void setIsReadyUpdater(std::function<bool()> updater);

protected:
    Inport(std::string_view identifier, Document help);

    bool circularConnection(const Port* port) const;
    void doConnectTo(Outport* outport);
    void doDisconnectFrom(Outport* outport);

    /**
     * Called by Outport::invalidate on its connected inports, which is call by
     * Processor::invalidate. Will by default invalidate its processor. From above in the
     * network.
     */
    virtual void invalidate(InvalidationLevel invalidationLevel);

    /**
     * Called with true by Outport::setValid called by Processor::setValid,
     * which is called after Processor:process. From above in the network.
     * Called with false (reset) by Processor::setValid after the Processor::process from below
     */
    virtual void setChanged(bool changed);

    // Called by the processor network.
    void callOnChangeIfChanged() const;

    static Document getDefaultPortInfo(const Inport& port, std::string_view portName);

    static Document getDefaultPortInfo(const Inport& port, std::string_view dataName,
                                       std::string_view portName);

    StateCoordinator<bool> isReady_;
    StateCoordinator<bool> isOptional_;

private:
    bool changed_;

    CallBackList onChangeCallback_;
    CallBackList onConnectCallback_;
    CallBackList onDisconnectCallback_;
    Dispatcher<void(Outport*)> onConnectDispatcher_;
    Dispatcher<void(Outport*)> onDisconnectDispatcher_;
};

}  // namespace inviwo
