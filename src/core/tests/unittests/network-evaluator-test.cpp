/*********************************************************************************
 *
 * Inviwo - Interactive Visualization Workshop
 *
 * Copyright (c) 2018-2026 Inviwo Foundation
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

#include <warn/push>
#include <warn/ignore/all>
#include <gtest/gtest.h>
#include <warn/pop>

#include <inviwo/core/common/inviwoapplication.h>
#include <inviwo/core/common/moduleaction.h>

#include <inviwo/core/processors/processor.h>
#include <inviwo/core/network/processornetwork.h>
#include <inviwo/core/network/processornetworkevaluator.h>
#include <inviwo/core/network/networklock.h>

#include <inviwo/core/properties/ordinalproperty.h>

#include <inviwo/core/ports/datainport.h>
#include <inviwo/core/ports/dataoutport.h>

#include <functional>

namespace inviwo {

namespace {

struct TestProcessor;

struct OnCallbacks {
    std::function<void(TestProcessor&)> onInit{};
    std::function<void(TestProcessor&)> onProcess{};
    std::function<void(TestProcessor&)> onNotReady{};
    std::function<void(TestProcessor&)> onPropModified{};
};

struct TestProcessor : Processor {
    explicit TestProcessor(std::string_view id, OnCallbacks callbacks = {})
        : Processor(id, id)
        , inport{"in"}
        , outport{"out"}
        , prop{"prop", "Int Property", util::ordinalSymmetricVector(-1)}
        , callbacks{std::move(callbacks)} {
        addProperty(prop);

        prop.onChange([this]() {
            if (this->callbacks.onPropModified) this->callbacks.onPropModified(*this);
        });
    }

    virtual const ProcessorInfo& getProcessorInfo() const override { return processorInfo_; }

    static const ProcessorInfo processorInfo_;

    virtual void initializeResources() override {
        if (callbacks.onInit) callbacks.onInit(*this);
    }
    virtual void process() override {
        if (callbacks.onProcess) callbacks.onProcess(*this);
    }
    virtual void doIfNotReady() override {
        if (callbacks.onNotReady) callbacks.onNotReady(*this);
    }

    DataInport<int> inport;
    DataOutport<int> outport;
    IntProperty prop;

    OnCallbacks callbacks;
};

// The Class Identifier has to be globally unique. Use a reverse DNS naming scheme
const ProcessorInfo TestProcessor::processorInfo_{
    "org.inviwo.TestProcessor",  // Class identifier
    "TestProcessor",             // Display name
    "Testing",                   // Category
    CodeState::Stable,           // Code state
    Tags::CPU,                   // Tags
};

struct Instrument {
    struct Calls {
        int init = 0;
        int process = 0;
        int notReady = 0;
        int propModified = 0;
    };

    explicit Instrument(TestProcessor& p) : name{p.getIdentifier()}, calls{} {
        p.callbacks.onInit = [this, f = p.callbacks.onInit](TestProcessor& p) {
            ++calls.init;
            if (f) f(p);
        };
        p.callbacks.onProcess = [this, f = p.callbacks.onProcess](TestProcessor& p) {
            ++calls.process;
            if (f) f(p);
        };
        p.callbacks.onNotReady = [this, f = p.callbacks.onNotReady](TestProcessor& p) {
            ++calls.notReady;
            if (f) f(p);
        };
        p.callbacks.onPropModified = [this, f = p.callbacks.onPropModified](TestProcessor& p) {
            ++calls.propModified;
            if (f) f(p);
        };
    }

    void check(Calls expected) const {
        SCOPED_TRACE(name + " TestProcessor");
        EXPECT_EQ(calls.init, expected.init);
        EXPECT_EQ(calls.process, expected.process);
        EXPECT_EQ(calls.notReady, expected.notReady);
        EXPECT_EQ(calls.propModified, expected.propModified);
    }
    void reset() {
        calls.init = 0;
        calls.process = 0;
        calls.notReady = 0;
        calls.propModified = 0;
    }
    void checkAndReset(Calls expected) {
        check(expected);
        reset();
    }

    std::string name;
    Calls calls;
};

auto createSource(std::string_view id, OnCallbacks callbacks = {}) {
    auto source = std::make_unique<TestProcessor>(id, std::move(callbacks));
    source->addPort(source->outport);
    return source;
}

auto createSink(std::string_view id, OnCallbacks callbacks = {}) {
    auto sink = std::make_unique<TestProcessor>(id, std::move(callbacks));
    sink->addPort(sink->inport);
    return sink;
}

auto createProcessor(std::string_view id, OnCallbacks callbacks = {}) {
    auto sink = std::make_unique<TestProcessor>(id, std::move(callbacks));
    sink->addPort(sink->inport);
    sink->addPort(sink->outport);
    return sink;
}

}  // namespace

TEST(NetworkEvaluator, Eval) {
    ProcessorNetwork network{InviwoApplication::getPtr()};
    const ProcessorNetworkEvaluator evaluator{&network};

    auto source = createSource("source", {.onProcess = [](TestProcessor& p) {
                                   p.outport.setData(std::make_shared<int>(0));
                               }});
    auto& src = *source;
    Instrument srcInst(src);

    {
        SCOPED_TRACE("Add source");
        network.addProcessor(std::move(source));
        srcInst.checkAndReset({});
    }

    auto sink = createSink("sink");
    auto& snk = *sink;
    Instrument snkInst(snk);

    {
        SCOPED_TRACE("Add sink");
        network.addProcessor(std::move(sink));
        snkInst.checkAndReset({.notReady = 1});
    }

    {
        SCOPED_TRACE("Add connection");
        network.addConnection(&src.outport, &snk.inport);
        srcInst.checkAndReset({.init = 1, .process = 1});
        snkInst.checkAndReset({.init = 1, .process = 1});
    }

    {
        SCOPED_TRACE("Invalid valid");
        src.invalidate(InvalidationLevel::Valid);
        srcInst.checkAndReset({});
        snkInst.checkAndReset({});
    }
    {
        SCOPED_TRACE("Invalid output");
        src.invalidate(InvalidationLevel::InvalidOutput);
        srcInst.checkAndReset({.process = 1});
        snkInst.checkAndReset({.process = 1});
    }
    {
        SCOPED_TRACE("Invalid resources");
        src.invalidate(InvalidationLevel::InvalidResources);
        srcInst.checkAndReset({.init = 1, .process = 1});
        snkInst.checkAndReset({.process = 1});
    }
    {
        SCOPED_TRACE("Locked network");
        const NetworkLock lock(&network);
        src.invalidate(InvalidationLevel::InvalidOutput);
        srcInst.checkAndReset({});
        snkInst.checkAndReset({});
        EXPECT_FALSE(src.isValid());
        EXPECT_FALSE(snk.isValid());
    }
    {
        SCOPED_TRACE("Unlocked network");
        srcInst.checkAndReset({.process = 1});
        snkInst.checkAndReset({.process = 1});
        EXPECT_TRUE(src.isValid());
        EXPECT_TRUE(snk.isValid());
    }
}

TEST(NetworkEvaluator, Error) {
    ProcessorNetwork network{InviwoApplication::getPtr()};
    ProcessorNetworkEvaluator evaluator{&network};

    bool shouldThrow = false;
    auto source = createSource("source", {.onProcess = [&shouldThrow](TestProcessor& p) {
                                   p.outport.setData(std::make_shared<int>(0));
                                   if (shouldThrow) {
                                       throw Exception(SourceContext{}, "Error");
                                   }
                               }});
    auto& src = *source;

    Instrument srcInst(src);

    {
        SCOPED_TRACE("Add source");
        network.addProcessor(std::move(source));
        srcInst.checkAndReset({});
    }

    auto sink = createSink("sink");
    auto& snk = *sink;
    Instrument snkInst(snk);

    {
        SCOPED_TRACE("Add sink");
        network.addProcessor(std::move(sink));
        snkInst.checkAndReset({.notReady = 1});
    }

    {
        SCOPED_TRACE("Add connection");
        network.addConnection(&src.outport, &snk.inport);
        srcInst.checkAndReset({.init = 1, .process = 1});
        snkInst.checkAndReset({.init = 1, .process = 1});
    }

    {
        SCOPED_TRACE("Invalid output");
        src.invalidate(InvalidationLevel::InvalidOutput);
        srcInst.checkAndReset({.process = 1});
        snkInst.checkAndReset({.process = 1});
    }

    {
        SCOPED_TRACE("Invalid output with throw");
        unsigned int throwCount = 0;
        evaluator.setExceptionHandler(
            [&throwCount](Processor*, EvaluationType, SourceContext) { ++throwCount; });

        shouldThrow = true;
        src.invalidate(InvalidationLevel::InvalidOutput);
        EXPECT_EQ(throwCount, 1);
        srcInst.checkAndReset({.process = 1});
        snkInst.checkAndReset({.notReady = 1});
    }
}

TEST(NetworkEvaluator, PropertyChange) {
    ProcessorNetwork network{InviwoApplication::getPtr()};
    const ProcessorNetworkEvaluator evaluator{&network};

    auto source = createSource("source", {.onProcess = [](TestProcessor& p) {
                                   p.outport.setData(std::make_shared<int>(p.prop.get()));
                               }});
    auto sink = createSink("sink");

    auto& src = *source;
    auto& snk = *sink;

    Instrument snkInst(snk);
    Instrument srcInst(src);

    network.addProcessor(std::move(source));
    network.addProcessor(std::move(sink));
    network.addConnection(&src.outport, &snk.inport);

    srcInst.reset();
    snkInst.reset();

    {
        SCOPED_TRACE("Change Property");
        src.prop.set(42);

        srcInst.checkAndReset({.process = 1, .propModified = 1});
        snkInst.checkAndReset({.process = 1});

        EXPECT_EQ(*snk.inport.getData(), 42);
    }
}

TEST(NetworkEvaluator, OutProperty) {
    ProcessorNetwork network{InviwoApplication::getPtr()};
    const ProcessorNetworkEvaluator evaluator{&network};

    auto source = createSource("source", {.onProcess = [](TestProcessor& p) {
                                   p.outport.setData(std::make_shared<int>(p.prop.get()));
                               }});
    auto sink = createSink(
        "sink", {.onProcess = [](TestProcessor& p) { p.prop.set(*p.inport.getData()); }});

    auto& src = *source;
    auto& snk = *sink;

    Instrument snkInst(snk);
    Instrument srcInst(src);

    network.addProcessor(std::move(source));
    network.addProcessor(std::move(sink));
    network.addConnection(&src.outport, &snk.inport);

    srcInst.reset();
    snkInst.reset();

    {
        SCOPED_TRACE("Change Property");
        src.prop.set(42);

        srcInst.checkAndReset({.process = 1, .propModified = 1});
        snkInst.checkAndReset({.process = 1, .propModified = 1});

        EXPECT_EQ(*snk.inport.getData(), 42);
        EXPECT_EQ(snk.prop.get(), 42);
    }
}

TEST(NetworkEvaluator, PropertyLink) {
    ProcessorNetwork network{InviwoApplication::getPtr()};
    const ProcessorNetworkEvaluator evaluator{&network};

    auto source1 = createSource("source1", {.onProcess = [](TestProcessor& p) {
                                    p.outport.setData(std::make_shared<int>(p.prop.get()));
                                }});
    auto sink1 = createSink("sink1");

    auto source2 = createSource("source2", {.onProcess = [](TestProcessor& p) {
                                    p.outport.setData(std::make_shared<int>(p.prop.get()));
                                }});
    auto sink2 = createSink("sink2");

    auto& src1 = *source1;
    auto& snk1 = *sink1;
    auto& src2 = *source2;
    auto& snk2 = *sink2;

    Instrument snkInst1(snk1);
    Instrument srcInst1(src1);
    Instrument snkInst2(snk2);
    Instrument srcInst2(src2);

    network.addProcessor(std::move(source1));
    network.addProcessor(std::move(sink1));
    network.addConnection(&src1.outport, &snk1.inport);

    network.addProcessor(std::move(source2));
    network.addProcessor(std::move(sink2));
    network.addConnection(&src2.outport, &snk2.inport);

    network.addLink(&src1.prop, &src2.prop);
    network.addLink(&src2.prop, &src1.prop);

    srcInst1.reset();
    snkInst1.reset();
    srcInst2.reset();
    snkInst2.reset();

    {
        SCOPED_TRACE("Change Property");
        src1.prop.set(42);

        srcInst1.checkAndReset({.process = 1, .propModified = 1});
        snkInst1.checkAndReset({.process = 1});

        srcInst2.checkAndReset({.process = 1, .propModified = 1});
        snkInst2.checkAndReset({.process = 1});

        EXPECT_EQ(*snk1.inport.getData(), 42);
    }
}

// NOLINTNEXTLINE(readability-function-cognitive-complexity)
TEST(NetworkEvaluator, UpwardsPropertyLink) {
    ProcessorNetwork network{InviwoApplication::getPtr()};
    const ProcessorNetworkEvaluator evaluator{&network};

    auto source = createSource("source", {.onProcess = [](TestProcessor& p) {
                                   p.outport.setData(std::make_shared<int>(p.prop.get()));
                               }});

    std::function<int(int)> processFunc = [](int x) { return x; };

    auto processor = createProcessor("processor", {.onProcess = [&processFunc](TestProcessor& p) {
                                         int value = *p.inport.getData();
                                         value = processFunc(value);
                                         p.outport.setData(std::make_shared<int>(value));
                                     }});

    auto sink = createSink(
        "sink", {.onProcess = [](TestProcessor& p) { p.prop.set(*p.inport.getData()); }});

    auto& src = *source;
    auto& prc = *processor;
    auto& snk = *sink;

    Instrument snkInst(snk);
    Instrument prcInst(prc);
    Instrument srcInst(src);

    network.addProcessor(std::move(source));
    network.addProcessor(std::move(processor));
    network.addProcessor(std::move(sink));
    network.addConnection(&src.outport, &prc.inport);
    network.addConnection(&prc.outport, &snk.inport);

    srcInst.reset();
    prcInst.reset();
    snkInst.reset();

    {
        SCOPED_TRACE("Change Property");
        src.prop.set(42);

        srcInst.checkAndReset({.process = 1, .propModified = 1});
        prcInst.checkAndReset({.process = 1});
        snkInst.checkAndReset({.process = 1, .propModified = 1});

        EXPECT_EQ(*snk.inport.getData(), 42);
        EXPECT_EQ(snk.prop.get(), 42);
    }

    {
        SCOPED_TRACE("Add Property Link");
        network.addLink(&src.prop, &snk.prop);
        network.addLink(&snk.prop, &src.prop);

        srcInst.checkAndReset({});
        prcInst.checkAndReset({});
        snkInst.checkAndReset({});
    }

    {
        SCOPED_TRACE("Change Property with link, identity function");
        src.prop.set(43);

        srcInst.checkAndReset({.process = 1, .propModified = 1});
        prcInst.checkAndReset({.process = 1});
        snkInst.checkAndReset({.process = 1, .propModified = 1});

        EXPECT_EQ(src.prop.get(), 43);
        EXPECT_EQ(snk.prop.get(), 43);
        EXPECT_EQ(*snk.inport.getData(), 43);
    }

    {
        SCOPED_TRACE("Change Property with link, plus1 function");
        // this will create an infinite loop, the network should terminate the evaluation after
        // a finite number of steps.
        processFunc = [](int x) { return x + 1; };
        src.prop.set(0);

        static constexpr int aFiniteNumber = 100;

        EXPECT_LT(srcInst.calls.process, aFiniteNumber);
        EXPECT_LT(prcInst.calls.process, aFiniteNumber);
        EXPECT_LT(snkInst.calls.process, aFiniteNumber);

        EXPECT_LT(srcInst.calls.propModified, aFiniteNumber);
        EXPECT_LT(snkInst.calls.propModified, aFiniteNumber);

        EXPECT_LT(src.prop.get(), aFiniteNumber);
        EXPECT_LT(snk.prop.get(), aFiniteNumber);
        EXPECT_LT(*snk.inport.getData(), aFiniteNumber);

        srcInst.reset();
        prcInst.reset();
        snkInst.reset();
    }

    {
        SCOPED_TRACE("Change Property with link, bounded plus1 function");
        // this will create an loop, that should converge and stop evaluating
        processFunc = [](int x) { return std::min(5, x + 1); };
        src.prop.set(0);

        srcInst.checkAndReset({.process = 6, .propModified = 6});
        prcInst.checkAndReset({.process = 6});
        snkInst.checkAndReset({.process = 6, .propModified = 6});

        EXPECT_EQ(src.prop.get(), 5);
        EXPECT_EQ(snk.prop.get(), 5);
        EXPECT_EQ(*snk.inport.getData(), 5);
    }
}

TEST(NetworkEvaluator, UpwardsPropertyLinkWithError) {
    ProcessorNetwork network{InviwoApplication::getPtr()};
    ProcessorNetworkEvaluator evaluator{&network};

    std::map<Processor*, unsigned int> throwCount;
    evaluator.setExceptionHandler(
        [&throwCount](Processor* p, EvaluationType, SourceContext) { ++throwCount[p]; });

    auto source = createSource("source", {.onProcess = [](TestProcessor& p) {
                                   p.outport.setData(std::make_shared<int>(p.prop.get()));
                               }});

    std::function<int(int)> processFunc = [](int x) { return x; };

    auto processor = createProcessor("processor", {.onProcess = [&processFunc](TestProcessor& p) {
                                         int value = *p.inport.getData();
                                         value = processFunc(value);
                                         p.outport.setData(std::make_shared<int>(value));
                                     }});

    auto sink = createSink("sink", {.onProcess = [](TestProcessor& p) {
                               p.prop.set(*p.inport.getData());

                               throw Exception(SourceContext{}, "Error");
                           }});

    auto& src = *source;
    auto& prc = *processor;
    auto& snk = *sink;

    Instrument snkInst(snk);
    Instrument prcInst(prc);
    Instrument srcInst(src);

    network.addProcessor(std::move(source));
    network.addProcessor(std::move(processor));
    network.addProcessor(std::move(sink));
    network.addConnection(&src.outport, &prc.inport);
    network.addConnection(&prc.outport, &snk.inport);

    network.addLink(&src.prop, &snk.prop);
    network.addLink(&snk.prop, &src.prop);

    srcInst.reset();
    prcInst.reset();
    snkInst.reset();
    for (auto& [k, v] : throwCount) {
        v = 0;
    }

    {
        SCOPED_TRACE("Change Property with link, bounded plus1 function");
        // this will create an loop, the network should converge after a few steps.
        processFunc = [](int x) { return std::min(5, x + 1); };
        src.prop.set(0);

        srcInst.checkAndReset({.process = 6, .propModified = 6});
        prcInst.checkAndReset({.process = 6});
        snkInst.checkAndReset({.init = 6, .process = 6, .propModified = 6});

        EXPECT_EQ(src.prop.get(), 5);
        EXPECT_EQ(snk.prop.get(), 5);
        EXPECT_EQ(*snk.inport.getData(), 5);

        EXPECT_EQ(throwCount[&src], 0);
        EXPECT_EQ(throwCount[&prc], 0);
        EXPECT_EQ(throwCount[&snk], 6);
    }
}

TEST(ModuleAction, StateDefaultsToEnabled) {
    const IntProperty property{"property", "Property"};
    const ModuleAction action{};

    EXPECT_EQ(action.state(property), ModuleAction::State::Enabled);
}

TEST(ModuleAction, StateCallbackReceivesObjectAndIsReevaluated) {
    IntProperty property{"property", "Property"};
    auto result = ModuleAction::State::Enabled;
    const ModuleAction action{.name = "Property action",
                              .group = "",
                              .callback = {},
                              .stateCallback = [&](const Property& p) {
                                  EXPECT_EQ(&p, &property);
                                  return result;
                              }};

    EXPECT_EQ(action.state(property), ModuleAction::State::Enabled);
    result = ModuleAction::State::Disabled;
    EXPECT_EQ(action.state(property), ModuleAction::State::Disabled);
    result = ModuleAction::State::Unavailable;
    EXPECT_EQ(action.state(property), ModuleAction::State::Unavailable);
}

TEST(ModuleAction, NetworkStateCallbackReceivesNetwork) {
    ProcessorNetwork network{InviwoApplication::getPtr()};
    const ModuleAction action{.name = "Network action",
                              .group = "",
                              .callback = {},
                              .stateCallback = [&](const ProcessorNetwork& n) {
                                  EXPECT_EQ(&n, &network);
                                  return ModuleAction::State::Disabled;
                              }};

    EXPECT_EQ(action.state(network), ModuleAction::State::Disabled);
}

TEST(ModuleAction, MismatchedStateCallbackFails) {
    const IntProperty property{"property", "Property"};
    const ModuleAction action{
        .name = "Network action",
        .group = "",
        .callback = {},
        .stateCallback = [](const ProcessorNetwork&) { return ModuleAction::State::Enabled; }};

    EXPECT_THROW(action.state(property), std::bad_variant_access);
}

}  // namespace inviwo
