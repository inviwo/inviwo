/*********************************************************************************
 *
 * Inviwo - Interactive Visualization Workshop
 *
 * Copyright (c) 2020-2026 Inviwo Foundation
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

#ifdef _MSC_VER
#pragma comment(linker, "/SUBSYSTEM:CONSOLE")
#ifdef IVW_ENABLE_MSVC_MEM_LEAK_TEST
#include <vld.h>
#endif
#endif

#include <inviwo/core/util/logcentral.h>
#include <inviwo/core/util/consolelogger.h>
#include <inviwo/testutil/configurablegtesteventlistener.h>
#include <inviwo/sgct/io/communication.h>

#include <sgct/config.h>

#include <warn/push>
#include <warn/ignore/all>
#include <gtest/gtest.h>
#include <warn/pop>

TEST(SGCT, CommandRoundTrip) {
    const std::vector<inviwo::SgctCommand> commands{
        inviwo::command::Nop{},
        inviwo::command::AddProcessor{"processor"},
        inviwo::command::RemoveProcessor{"remove"},
        inviwo::command::AddConnection{"connection"},
        inviwo::command::RemoveConnection{"connection"},
        inviwo::command::AddLink{"link"},
        inviwo::command::RemoveLink{"link"},
        inviwo::command::Update{"property"},
        inviwo::command::Stats{true},
    };
    std::vector<inviwo::SgctCommand> decoded;
    inviwo::util::decode(inviwo::util::encode(commands), decoded);

    ASSERT_EQ(decoded.size(), commands.size() - 1);
    EXPECT_EQ(std::get<inviwo::command::AddProcessor>(decoded[0]).data, "processor");
    EXPECT_EQ(std::get<inviwo::command::RemoveProcessor>(decoded[1]).data, "remove");
    EXPECT_EQ(std::get<inviwo::command::AddConnection>(decoded[2]).data, "connection");
    EXPECT_EQ(std::get<inviwo::command::RemoveConnection>(decoded[3]).data, "connection");
    EXPECT_EQ(std::get<inviwo::command::AddLink>(decoded[4]).data, "link");
    EXPECT_EQ(std::get<inviwo::command::RemoveLink>(decoded[5]).data, "link");
    EXPECT_EQ(std::get<inviwo::command::Update>(decoded[6]).data, "property");
    EXPECT_TRUE(std::get<inviwo::command::Stats>(decoded[7]).show);
}

TEST(SGCT, LegacyClusterConfiguration) {
    constexpr auto config = R"({
        "version": 1,
        "masteraddress": "localhost",
        "nodes": [{"address": "localhost", "port": 20401, "windows": [{
            "size": {"x": 512, "y": 512},
            "viewports": [{"projection": {
                "type": "FisheyeProjection", "fov": 180, "tilt": 90
            }}]
        }]}]
    })";
    constexpr auto updatedConfig = R"({
        "version": 2,
        "serveraddress": "localhost",
        "nodes": [{"address": "localhost", "port": 20401, "windows": [{
            "size": {"x": 512, "y": 512},
            "viewports": [{"projection": {
                "type": "FisheyeProjection", "fov": 180,
                "orientation": {"pitch": -90, "yaw": 0, "roll": 0}
            }}]
        }]}]
    })";
    const auto cluster = sgct::readJsonConfig(config);
    const auto updated = sgct::readJsonConfig(updatedConfig);
    EXPECT_TRUE(cluster.success);
    EXPECT_EQ(cluster.serverAddress, "localhost");
    ASSERT_EQ(cluster.nodes.size(), 1);
    EXPECT_EQ(cluster.nodes[0].port, 20401);
    EXPECT_EQ(cluster.nodes, updated.nodes);
}

// NOLINTNEXTLINE(bugprone-exception-escape)
int main(int argc, char** argv) {
    inviwo::LogCentral::init();
    auto logger = std::make_shared<inviwo::ConsoleLogger>();
    inviwo::LogCentral::getPtr()->setVerbosity(inviwo::LogVerbosity::Error);
    inviwo::LogCentral::getPtr()->registerLogger(logger);

    int ret = -1;
    {
#ifdef IVW_ENABLE_MSVC_MEM_LEAK_TEST
        VLDDisable();
        ::testing::InitGoogleTest(&argc, argv);
        VLDEnable();
#else
        ::testing::InitGoogleTest(&argc, argv);
#endif
        inviwo::ConfigurableGTestEventListener::setup();
        ret = RUN_ALL_TESTS();
    }
    return ret;
}
