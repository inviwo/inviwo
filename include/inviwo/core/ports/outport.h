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
#include <inviwo/core/util/statecoordinator.h>
#include <inviwo/core/util/callback.h>

#include <vector>
#include <functional>

namespace inviwo {

class Event;
class Inport;
class Processor;

/**
 * @brief Abstract base class for all outports
 * The Outport can be connected to an arbitrary number of Inports.
 */
class IVW_CORE_API Outport : public Port {
    friend class Inport;
    friend class Processor;

public:
    Outport(const Outport&) = delete;
    Outport(Outport&&) = delete;
    Outport& operator=(const Outport&) = delete;
    Outport& operator=(Outport&&) = delete;
    virtual ~Outport();
    virtual bool isConnected() const override;

    /**
     * An outport is ready if it has data and is valid. The port is set valid after its
     * processor successfully finishes processing.
     * @see invalidate @see setValid
     */
    virtual bool isReady() const override;

    /**
     * Called by Processor::invalidate, will invalidate its connected inports.
     * @note Port is set to valid after its processor successfully finish processing.
     * @see setValid
     */
    virtual void invalidate(InvalidationLevel invalidationLevel);

    /**
     * Propagate events upwards, i.e. to the owning processor.
     */
    virtual void propagateEvent(Event* event, Inport* source);

    bool isConnectedTo(const Inport* port) const;
    const std::vector<Inport*>& getConnectedInports() const;

    /**
     * Called each time connected to an inport.
     */
    const BaseCallBack* onConnect(std::function<void()> lambda);
    /**
     * Called each time disconnected from an inport.
     */
    const BaseCallBack* onDisconnect(std::function<void()> lambda);
    void removeOnConnect(const BaseCallBack* callback);
    void removeOnDisconnect(const BaseCallBack* callback);
    /**
     * Called by Processor::setValid, will call setValid its connected inports.
     */
    virtual void setValid();

    /**
     * Query if the outport has any data
     */
    virtual bool hasData() const = 0;

    /**
     * Clear the outport of any data
     */
    virtual void clear() = 0;

protected:
    /**
     * @note The internal isReady_ lambda function must be set by derived class, e.g.,
     * perform isReady_.setUpdate(...) in the constructor of your derived class as in DataOutport.
     */
    Outport(std::string_view identifier, Document help);

    // These function are only called by the corresponding inport.
    virtual void connectTo(Inport* port);
    virtual void disconnectFrom(Inport* port);

    static Document getDefaultPortInfo(const Outport& port, std::string_view portName);

    static Document getDefaultPortInfo(const Outport& port,
                                       std::string_view dataName, std::string_view portName);

    StateCoordinator<bool> isReady_;
    InvalidationLevel invalidationLevel_;
    std::vector<Inport*> connectedInports_;

    CallBackList onConnectCallback_;
    CallBackList onDisconnectCallback_;
};

}  // namespace inviwo
