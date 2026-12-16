/*********************************************************************************
 *
 * Inviwo - Interactive Visualization Workshop
 *
 * Copyright (c) 2022-2026 Inviwo Foundation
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

#include <inviwo/sgct/sgctmoduledefine.h>

#include <inviwo/core/util/logcentral.h>
#include <inviwo/core/util/stdextensions.h>
#include <inviwo/core/util/filesystem.h>

#include <sgct/sgct.h>

#include <optional>
#include <string>
#include <vector>
#include <variant>

namespace inviwo {

namespace command {
struct Nop {};
struct AddProcessor {
    std::string data{};
};
struct RemoveProcessor {
    std::string data{};
};
struct AddConnection {
    std::string data{};
};
struct RemoveConnection {
    std::string data{};
};
struct AddLink {
    std::string data{};
};
struct RemoveLink {
    std::string data{};
};
struct Update {
    std::string data{};
};
struct Stats {
    bool show = false;
};
struct SelectCanvas {
    std::string identifier;
};
struct Brush {
    std::string managerPath;  ///< Port path, see Port::getPath(), identifying the manager
    int action{};              ///< BrushingAction
    std::string target;       ///< BrushingTarget::getString()
    std::string source;       ///< filter source, empty for Select/Highlight
    std::vector<std::byte> bitmap;  ///< BitSet::toBytes()
};
struct ClearBrush {
    std::string managerPath;
    int action{};
    std::string target;
};
}  // namespace command

using SgctCommand =
    std::variant<command::Nop, command::AddProcessor, command::RemoveProcessor,
                 command::AddConnection, command::RemoveConnection, command::AddLink,
                 command::RemoveLink, command::Update, command::Stats, command::SelectCanvas,
                 command::Brush, command::ClearBrush>;

namespace util {

inline auto encode(const std::vector<SgctCommand>& commands) -> std::vector<std::byte> {
    std::vector<std::byte> bytes;
    for (const auto& command : commands) {
        sgct::serializeObject(bytes, command.index());
        std::visit(
            util::overloaded{
                [](const command::Nop&) {},
                [&](const command::AddProcessor& update) {
                    sgct::serializeObject(bytes, update.data);
                },
                [&](const command::RemoveProcessor& update) {
                    sgct::serializeObject(bytes, update.data);
                },
                [&](const command::AddConnection& update) {
                    sgct::serializeObject(bytes, update.data);
                },
                [&](const command::RemoveConnection& update) {
                    sgct::serializeObject(bytes, update.data);
                },
                [&](const command::AddLink& update) { sgct::serializeObject(bytes, update.data); },
                [&](const command::RemoveLink& update) {
                    sgct::serializeObject(bytes, update.data);
                },
                [&](const command::Update& update) { sgct::serializeObject(bytes, update.data); },
                [&](const command::Stats& stats) { sgct::serializeObject(bytes, stats.show); },
                [&](const command::SelectCanvas& canvas) {
                    sgct::serializeObject(bytes, canvas.identifier);
                },
                [&](const command::Brush& brush) {
                    sgct::serializeObject(bytes, brush.managerPath);
                    sgct::serializeObject(bytes, brush.action);
                    sgct::serializeObject(bytes, brush.target);
                    sgct::serializeObject(bytes, brush.source);
                    sgct::serializeObject(bytes, brush.bitmap);
                },
                [&](const command::ClearBrush& clear) {
                    sgct::serializeObject(bytes, clear.managerPath);
                    sgct::serializeObject(bytes, clear.action);
                    sgct::serializeObject(bytes, clear.target);
                }},
            command);
    }
    return bytes;
}

inline void decode(const std::vector<std::byte>& bytes, std::vector<SgctCommand>& commands) {
    unsigned int pos = 0;

    while (pos < bytes.size()) {
        size_t index = 0;
        sgct::deserializeObject(bytes, pos, index);

        switch (index) {
            case 0:  // Nop
                break;
            case 1: {  // AddProcessor
                std::string data;
                sgct::deserializeObject(bytes, pos, data);
                commands.emplace_back(command::AddProcessor{std::move(data)});
                break;
            }
            case 2: {  // RemoveProcessor
                std::string data;
                sgct::deserializeObject(bytes, pos, data);
                commands.emplace_back(command::RemoveProcessor{std::move(data)});
                break;
            }
            case 3: {  // AddConnection
                std::string data;
                sgct::deserializeObject(bytes, pos, data);
                commands.emplace_back(command::AddConnection{std::move(data)});
                break;
            }
            case 4: {  // RemoveConnection
                std::string data;
                sgct::deserializeObject(bytes, pos, data);
                commands.emplace_back(command::RemoveConnection{std::move(data)});
                break;
            }
            case 5: {  // AddLink
                std::string data;
                sgct::deserializeObject(bytes, pos, data);
                commands.emplace_back(command::AddLink{std::move(data)});
                break;
            }
            case 6: {  // RemoveLink
                std::string data;
                sgct::deserializeObject(bytes, pos, data);
                commands.emplace_back(command::RemoveLink{std::move(data)});
                break;
            }
            case 7: {  // Update
                std::string data;
                sgct::deserializeObject(bytes, pos, data);
                commands.emplace_back(command::Update{std::move(data)});
                break;
            }
            case 8: {  // Stats
                bool show = false;
                sgct::deserializeObject(bytes, pos, show);
                commands.emplace_back(command::Stats{show});
                break;
            }
            case 9: {  // SelectCanvas
                std::string identifier;
                sgct::deserializeObject(bytes, pos, identifier);
                commands.emplace_back(command::SelectCanvas{std::move(identifier)});
                break;
            }
            case 10: {  // Brush
                command::Brush brush;
                sgct::deserializeObject(bytes, pos, brush.managerPath);
                sgct::deserializeObject(bytes, pos, brush.action);
                sgct::deserializeObject(bytes, pos, brush.target);
                sgct::deserializeObject(bytes, pos, brush.source);
                sgct::deserializeObject(bytes, pos, brush.bitmap);
                commands.emplace_back(std::move(brush));
                break;
            }
            case 11: {  // ClearBrush
                command::ClearBrush clear;
                sgct::deserializeObject(bytes, pos, clear.managerPath);
                sgct::deserializeObject(bytes, pos, clear.action);
                sgct::deserializeObject(bytes, pos, clear.target);
                commands.emplace_back(std::move(clear));
                break;
            }
            default: {
                throw Exception(SourceContext{}, "Decode error");
            }
        }
    }
}

}  // namespace util

}  // namespace inviwo
