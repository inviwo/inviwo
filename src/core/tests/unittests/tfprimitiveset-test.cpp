/*********************************************************************************
 *
 * Inviwo - Interactive Visualization Workshop
 *
 * Copyright (c) 2019-2026 Inviwo Foundation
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

#include <inviwo/core/datastructures/tfprimitiveset.h>
#include <inviwo/core/datastructures/transferfunction.h>
#include <inviwo/core/datastructures/datamapper.h>
#include <inviwo/core/properties/transferfunctionproperty.h>
#include <inviwo/core/util/exception.h>

#include <algorithm>
#include <iostream>
#include <vector>

namespace inviwo {

TEST(TFSampling, empty) {
    const TransferFunction tf;

    EXPECT_EQ(vec4(0.0f), tf.sample(0.0));
    EXPECT_EQ(vec4(0.0f), tf.sample(0.3));
    EXPECT_EQ(vec4(0.0f), tf.sample(1.2));
}

TEST(TFSampling, constant) {
    vec4 color{1.0f, 0.0f, 0.5f, 1.0f};
    const TransferFunction tf{{{.pos = 0.5, .color = color}}};

    EXPECT_EQ(color, tf.sample(0.0));
    EXPECT_EQ(color, tf.sample(0.3));
    EXPECT_EQ(color, tf.sample(0.5));
    EXPECT_EQ(color, tf.sample(1.0));

    // check outside of TF boundaries
    EXPECT_EQ(color, tf.sample(-0.3)) << "TF sampling < 0 not clamped to [0,1]";
    EXPECT_EQ(color, tf.sample(1.3)) << "TF sampling > 1 not clamped to [0,1]";
}

TEST(TFSampling, step) {
    vec4 color1{0.0f, 1.0f, 0.0f, 0.5f};
    vec4 color2{1.0f, 0.0f, 0.5f, 1.0f};
    const TransferFunction tf{{{.pos = 0.4999, .color = color1}, {.pos = 0.5, .color = color2}}};

    EXPECT_EQ(color1, tf.sample(0.4));
    EXPECT_EQ(color2, tf.sample(0.6));
}

namespace {

// Verifies that the primitives stay sorted during every intermediate update
struct OrderCheckingObserver : TFPrimitiveSetObserver {
    virtual void onTFPrimitiveChanged(const TFPrimitiveSet& set, const TFPrimitive&) override {
        EXPECT_TRUE(std::ranges::is_sorted(set, std::ranges::less{}, &TFPrimitive::getPosition));
    }
};

}  // namespace

TEST(TFSetMode, toAbsoluteNarrowRange) {
    // value range width < 1: both points move right, the right one with the smaller displacement,
    // so they have to be updated in descending order to stay sorted at all times
    TransferFunction tf{{{.pos = 0.0, .color = vec4{1.0f}}, {.pos = 0.01, .color = vec4{1.0f}}}};
    OrderCheckingObserver observer;
    tf.addObserver(&observer);

    tf.setMode(PrimitiveSetMode::Absolute, DataMapper{dvec2{0.5, 0.6}});

    ASSERT_EQ(size_t{2}, tf.size());
    EXPECT_DOUBLE_EQ(0.5, tf[0].getPosition());
    EXPECT_DOUBLE_EQ(0.501, tf[1].getPosition());
}

TEST(TFSetMode, toRelativeWideRange) {
    // value range width >= 1: both points move left, the left one with the larger displacement,
    // so they have to be updated in ascending order to stay sorted at all times
    TransferFunction tf{{{.pos = 90.0, .color = vec4{1.0f}}, {.pos = 99.0, .color = vec4{1.0f}}},
                        PrimitiveSetMode::Absolute};
    OrderCheckingObserver observer;
    tf.addObserver(&observer);

    tf.setMode(PrimitiveSetMode::Relative, DataMapper{dvec2{-100.0, 100.0}});

    ASSERT_EQ(size_t{2}, tf.size());
    EXPECT_DOUBLE_EQ(0.95, tf[0].getPosition());
    EXPECT_DOUBLE_EQ(0.995, tf[1].getPosition());
}

TEST(TFSampling, linear) {
    vec4 color1{0.0f, 1.0f, 0.0f, 0.5f};
    vec4 color2{1.0f, 0.0f, 0.5f, 1.0f};
    const TransferFunction tf{{{.pos = 0.25, .color = color1}, {.pos = 0.75, .color = color2}}};

    EXPECT_EQ(color1, tf.sample(0.0));
    EXPECT_EQ(color1, tf.sample(0.25));
    EXPECT_EQ(glm::mix(color1, color2, 0.5), tf.sample(0.5));
    EXPECT_EQ(color2, tf.sample(1.0));
}

TEST(TFPropertyBulkUpdate, nestedNotifiesOnce) {
    TransferFunctionProperty prop{"tf", "TF", TransferFunction{}};
    int count = 0;
    prop.onChange([&]() { ++count; });

    prop.get().beginBulkUpdate();
    prop.get().beginBulkUpdate();
    prop.get().add(0.5, vec4{1.0f});
    prop.get().endBulkUpdate();
    EXPECT_EQ(0, count) << "inner end of nested bulk update must not notify";
    prop.get().endBulkUpdate();
    EXPECT_EQ(1, count);
}

TEST(TFPropertyBulkUpdate, unchangedDoesNotNotify) {
    TransferFunctionProperty prop{"tf", "TF", TransferFunction{}};
    int count = 0;
    prop.onChange([&]() { ++count; });

    prop.get().clear();
    EXPECT_EQ(0, count) << "clearing an empty TF must not notify";
}

// NOLINTNEXTLINE(readability-function-cognitive-complexity)
TEST(TFPropertyBulkUpdate, exceptionEndsBulkUpdate) {
    TransferFunctionProperty prop{"tf", "TF", TransferFunction{}};
    int count = 0;
    prop.onChange([&]() { ++count; });

    const std::vector<TFPrimitiveData> outOfRange{{.pos = 2.0, .color = vec4{1.0f}}};
    EXPECT_THROW(prop.get().set(outOfRange), RangeException);

    prop.get().add(0.5, vec4{1.0f});
    EXPECT_EQ(1, count) << "bulk update flag must be reset after an exception";
}

}  // namespace inviwo
