/*********************************************************************************
 *
 * Inviwo - Interactive Visualization Workshop
 *
 * Copyright (c) 2026 Inviwo Foundation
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

#include <inviwo/core/util/caseconversion.h>

#include <string>
#include <string_view>

using namespace std::string_view_literals;

namespace inviwo {

TEST(CaseConversion, dotSeparatedToPascalCase) {
    EXPECT_EQ(std::string{}, dotSeparatedToPascalCase({}));
    EXPECT_EQ(std::string{}, dotSeparatedToPascalCase("."));
    EXPECT_EQ(std::string{"A"}, dotSeparatedToPascalCase("a"));
    EXPECT_EQ(std::string{"ABC"}, dotSeparatedToPascalCase("a.b.c"));
    EXPECT_EQ(std::string{"ABC"}, dotSeparatedToPascalCase("a.b.c."));
    EXPECT_EQ(std::string{"ABC"}, dotSeparatedToPascalCase(".a.b.c"));
    EXPECT_EQ(std::string{"Foo"}, dotSeparatedToPascalCase("foo"));
    EXPECT_EQ(std::string{"FooBar"}, dotSeparatedToPascalCase("foo.bar"));
}

TEST(CaseConversion, camelCaseToHeader) {
    EXPECT_EQ(std::string{}, camelCaseToHeader({}));
    EXPECT_EQ(std::string{"Aa Bb Cc"}, camelCaseToHeader("AaBbCc"));
    EXPECT_EQ(std::string{"This Is ATest"}, camelCaseToHeader("ThisIsATest"));
    EXPECT_EQ(std::string{"This Is a Test"}, camelCaseToHeader("ThisIs a Test"));
    EXPECT_EQ(std::string{"Aa B12 Cc"}, camelCaseToHeader("Aa B12Cc"));

    std::string dest{};
    camelCaseToHeader("AaBbCc", dest);
    EXPECT_EQ(std::string{"Aa Bb Cc"}, dest);

    dest = std::string{"append-"};
    camelCaseToHeader("AaBbCc", dest);
    EXPECT_EQ(std::string{"append-Aa Bb Cc"}, dest);

    dest = std::string{"append-"};
    camelCaseToHeader("aAa", dest);
    EXPECT_EQ(std::string{"append-A Aa"}, dest);
}

TEST(CaseConversion, titleCase) {
    EXPECT_EQ(std::string{}, util::titleCase({}));
    EXPECT_EQ(std::string{"Foo"}, util::titleCase({"foo"}));
    EXPECT_EQ(std::string{"Foo Bar"}, util::titleCase({"foo bar"}));
    EXPECT_EQ(std::string{"Foo Bar"}, util::titleCase({"foo bAR"}));
    EXPECT_EQ(std::string{"CFD Simulation"}, util::titleCase({"CFD simulation"}));
    EXPECT_EQ(std::string{"The Brown Fox Jumps on a Box"},
              util::titleCase({"the brown fox jumps on a box"}));
    EXPECT_EQ(std::string{"The the a an on up"}, util::titleCase({"The the a an on up"}));
}

}  // namespace inviwo
