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

#include <inviwo/core/processors/processortags.h>

#include <fmt/format.h>

namespace inviwo {

TEST(ProcessorTags, FormatTag) {
    EXPECT_EQ(fmt::format("{}", Tags::GL), "GL");
    EXPECT_EQ(fmt::format("{}", Tag{"Custom"}), "Custom");
    EXPECT_EQ(fmt::format("{:>5}", Tags::CPU), "  CPU");
}

TEST(ProcessorTags, FormatTags) {
    EXPECT_EQ(fmt::format("{}", Tags{}), "");
    EXPECT_EQ(fmt::format("{}", Tags{Tags::CPU}), "CPU");
    EXPECT_EQ(fmt::format("{}", Tags::CPU | Tags::GL | Tag{"Volume"}), "CPU, GL, Volume");
    EXPECT_EQ(fmt::format("{:<10}|", Tags{Tags::GL}), "GL        |");
}

TEST(ProcessorTags, GetString) {
    EXPECT_EQ(Tags{}.getString(), "");
    EXPECT_EQ(Tags{"CPU, Volume, Information"}.getString(), "CPU, Volume, Information");
    EXPECT_EQ((Tags::CPU | Tags::GL).getString(), "CPU, GL");
}

}  // namespace inviwo
