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

#include <inviwo/sgct/networksyncmanager.h>

#include <inviwo/core/processors/processor.h>
#include <inviwo/core/processors/canvasprocessor.h>
#include <inviwo/core/network/networkedge.h>
#include <inviwo/core/network/processornetwork.h>
#include <inviwo/sgct/io/communication.h>
#include <inviwo/sgct/sgctutil.h>
#include <inviwo/core/common/inviwoapplication.h>
#include <inviwo/core/network/workspacemanager.h>
#include <inviwo/core/util/rendercontext.h>
#include <inviwo/core/util/logcentral.h>
#include <inviwo/core/datastructures/bitset.h>
#include <modules/brushingandlinking/datastructures/brushingaction.h>
#include <modules/brushingandlinking/ports/brushingandlinkingports.h>

namespace inviwo {

NetworkSyncServer::NetworkSyncServer(ProcessorNetwork& net, const SGCTSettings* settings)
    : net_{net}, settings_{settings} {
    if (!net_.isEmpty()) {
        throw Exception{SourceContext{},
                        "We expect the network to be empty when the server is created"};
    }

    net_.addObserver(this);
}

const std::vector<SgctCommand>& NetworkSyncServer::getCommands() {
    const std::scoped_lock lock{commandsMutex_};
    collectPropertyChanges();
    return commands_;
}
void NetworkSyncServer::clearCommands() {
    const std::scoped_lock lock{commandsMutex_};
    commands_.clear();
}

std::vector<std::byte> NetworkSyncServer::getEncodedCommandsAndClear() {
    const std::scoped_lock lock{commandsMutex_};
    collectPropertyChanges();
    auto bytes = inviwo::util::encode(commands_);
    commands_.clear();
    return bytes;
}

template <typename Command, typename Item>
SgctCommand create(const Item& item) {
    Serializer s{""};
    s.serialize("edge", NetworkEdge{item});
    std::stringstream ss;
    s.writeFile(ss, false);
    return Command{std::move(ss).str()};
}

void NetworkSyncServer::onProcessorNetworkDidAddProcessor(Processor* processor) {
    processor->ProcessorObservable::addObserver(this);

    Serializer s{""};
    s.serialize("processor", processor);
    std::stringstream ss;
    s.writeFile(ss, false);

    {
        const std::scoped_lock lock{commandsMutex_};
        commands_.emplace_back(command::AddProcessor{std::move(ss).str()});
    }

    observeBrushingManagers(processor);
}
void NetworkSyncServer::onProcessorNetworkDidRemoveProcessor(Processor* processor) {
    processor->ProcessorObservable::removeObserver(this);
    collectPropertyChanges();

    brushingSyncHandles_.erase(processor);

    const std::scoped_lock lock{commandsMutex_};
    commands_.emplace_back(command::RemoveProcessor{std::string{processor->getIdentifier()}});
}
void NetworkSyncServer::onProcessorNetworkDidAddConnection(const PortConnection& connection) {
    collectPropertyChanges();
    const std::scoped_lock lock{commandsMutex_};
    commands_.emplace_back(create<command::AddConnection>(connection));
}
void NetworkSyncServer::onProcessorNetworkDidRemoveConnection(const PortConnection& connection) {
    collectPropertyChanges();
    const std::scoped_lock lock{commandsMutex_};
    commands_.emplace_back(create<command::RemoveConnection>(connection));
}
void NetworkSyncServer::onProcessorNetworkDidAddLink(const PropertyLink& link) {
    collectPropertyChanges();
    const std::scoped_lock lock{commandsMutex_};
    commands_.emplace_back(create<command::AddLink>(link));
}
void NetworkSyncServer::onProcessorNetworkDidRemoveLink(const PropertyLink& link) {
    collectPropertyChanges();
    const std::scoped_lock lock{commandsMutex_};
    commands_.emplace_back(create<command::RemoveLink>(link));
}

void NetworkSyncServer::showStats(bool show) {
    const std::scoped_lock lock{commandsMutex_};
    commands_.emplace_back(command::Stats{show});
}

void NetworkSyncServer::selectCanvas(std::string_view identifier) {
    const std::scoped_lock lock{commandsMutex_};
    commands_.emplace_back(command::SelectCanvas{std::string{identifier}});
}

void NetworkSyncServer::observeBrushingManagers(Processor* processor) {
    std::vector<DispatcherHandle<void(const BrushingAndLinkingManager::BrushingSyncEvent&)>>
        handles;

    const auto registerManager = [&](Port* port, BrushingAndLinkingManager& manager) {
        handles.push_back(
            manager.onBrushingSync([this, port](const BrushingAndLinkingManager::BrushingSyncEvent& e) {
                const std::scoped_lock lock{commandsMutex_};
                if (e.op == BrushingAndLinkingManager::BrushingSyncOp::Brush) {
                    commands_.emplace_back(command::Brush{port->getPath(),
                                                           static_cast<int>(e.action),
                                                           std::string{e.target.getString()},
                                                           std::string{e.source},
                                                           e.indices->toBytes()});
                } else {
                    commands_.emplace_back(command::ClearBrush{port->getPath(),
                                                                static_cast<int>(e.action),
                                                                std::string{e.target.getString()}});
                }
            }));
    };

    for (auto* inport : processor->getInports()) {
        if (auto* bnl = dynamic_cast<BrushingAndLinkingInport*>(inport)) {
            registerManager(inport, bnl->getManager());
        }
    }
    for (auto* outport : processor->getOutports()) {
        if (auto* bnl = dynamic_cast<BrushingAndLinkingOutport*>(outport)) {
            registerManager(outport, bnl->getManager());
        }
    }

    if (!handles.empty()) {
        brushingSyncHandles_[processor] = std::move(handles);
    }
}

void NetworkSyncServer::onAboutPropertyChange(Property* property) {
    if (property) {
        const std::scoped_lock lock{modifiedMutex_};
        modified_.push_back(property);
    }
}

void NetworkSyncServer::collectPropertyChanges() {
    const auto getOwners = [](Property* p) {
        std::vector<PropertyOwner*> owners;
        PropertyOwner* owner = p->getOwner();
        while (owner) {
            owners.push_back(owner);
            owner = owner->getOwner();
        }
        std::reverse(owners.begin(), owners.end());
        return owners;
    };

    using PathAndProperty = std::pair<std::vector<PropertyOwner*>, Property*>;
    std::vector<PathAndProperty> pathAndProperties;
    {
        const std::scoped_lock lock{modifiedMutex_};
        if (modified_.empty()) return;

        std::sort(modified_.begin(), modified_.end());
        modified_.erase(std::unique(modified_.begin(), modified_.end()), modified_.end());

        std::transform(modified_.begin(), modified_.end(), std::back_inserter(pathAndProperties),
                       [&](auto* p) { return PathAndProperty{getOwners(p), p}; });
        modified_.clear();
    }

    std::sort(pathAndProperties.begin(), pathAndProperties.end(),
              [](const PathAndProperty& a, const PathAndProperty& b) {
                  if (a.first == b.first) {
                      return a.second < b.second;
                  } else {
                      return a.first < b.first;
                  }
              });

    auto newEnd = std::unique(pathAndProperties.begin(), pathAndProperties.end(),
                              [](const PathAndProperty& a, const PathAndProperty& b) {
                                  const auto& pathA = a.first;
                                  const auto& pathB = b.first;
                                  const auto& propA = a.second;
                                  const auto& propB = b.second;
                                  if (pathA.size() > pathB.size()) {
                                      return false;
                                  } else if (pathA.size() == pathB.size()) {
                                      return pathA == pathB && propA == propB;
                                  } else {
                                      return std::equal(pathA.begin(), pathA.end(), pathB.begin(),
                                                        pathB.begin() + pathA.size());
                                  }
                              });

    std::vector<Property*> unique;
    std::transform(pathAndProperties.begin(), newEnd, std::back_inserter(unique),
                   [](const PathAndProperty& a) { return a.second; });

    // Only send one of the properties in a set of linked properties
    // NOLINTBEGIN(readability-simplify-boolean-expr)
    auto linked = [&](Property* a, Property* b) {
        auto alinks = net_.getPropertiesLinkedTo(a);
        if (!util::contains(alinks, b)) return false;

        auto blinks = net_.getPropertiesLinkedTo(b);
        if (!util::contains(blinks, a)) return false;

        return true;
    };
    // NOLINTEND(readability-simplify-boolean-expr)

    std::vector<Property*> uniqueAfterLinks;
    for (auto* p : unique) {
        if (!util::contains_if(uniqueAfterLinks, [&](Property* b) { return linked(p, b); })) {
            uniqueAfterLinks.push_back(p);
        }
    }

    std::vector<std::string> paths;
    std::transform(uniqueAfterLinks.begin(), uniqueAfterLinks.end(), std::back_inserter(paths),
                   [](auto* p) { return std::string{p->getPath()}; });

    if (settings_ && settings_->logModifiedProperties) {
        log::info("Modfifed:\n\t{}", fmt::join(paths, "\n\t"));
    }

    Serializer s{""};
    s.serialize("paths", paths);
    s.serialize("modified", uniqueAfterLinks);
    std::stringstream ss;
    s.writeFile(ss, false);
    commands_.emplace_back(command::Update{std::move(ss).str()});
}

NetworkSyncClient::NetworkSyncClient(ProcessorNetwork& net)
    : net_{net}, wm_{*net_.getApplication()->getWorkspaceManager()} {}

namespace {
BrushingAndLinkingManager* resolveBrushingManager(ProcessorNetwork& net, std::string_view path) {
    auto* port = net.getPort(path);
    if (auto* inport = dynamic_cast<BrushingAndLinkingInport*>(port)) {
        return &inport->getManager();
    }
    if (auto* outport = dynamic_cast<BrushingAndLinkingOutport*>(port)) {
        return &outport->getManager();
    }
    return nullptr;
}
}  // namespace

void NetworkSyncClient::applyCommands(const std::vector<SgctCommand>& commands) {
    RenderContext::getPtr()->activateDefaultRenderContext();

    for (const auto& command : commands) {
        try {
            std::visit(util::overloaded{[](const command::Nop&) {},
                                        [&](const command::AddProcessor& update) {
                                            std::stringstream is{update.data};
                                            auto d = wm_.createWorkspaceDeserializer(is, "");
                                            std::shared_ptr<Processor> processor;
                                            d.deserialize("processor", processor);
                                            net_.addProcessor(std::move(processor));
                                        },
                                        [&](const command::RemoveProcessor& update) {
                                            net_.removeProcessor(update.data);
                                        },
                                        [&](const command::AddConnection& update) {
                                            std::stringstream is{update.data};
                                            auto d = wm_.createWorkspaceDeserializer(is, "");
                                            NetworkEdge edge;
                                            d.deserialize("edge", edge);
                                            net_.addConnection(edge.toConnection(net_));
                                        },
                                        [&](const command::RemoveConnection& update) {
                                            std::stringstream is{update.data};
                                            auto d = wm_.createWorkspaceDeserializer(is, "");
                                            NetworkEdge edge;
                                            d.deserialize("edge", edge);
                                            net_.removeConnection(edge.toConnection(net_));
                                        },
                                        [&](const command::AddLink& update) {
                                            std::stringstream is{update.data};
                                            auto d = wm_.createWorkspaceDeserializer(is, "");
                                            NetworkEdge edge;
                                            d.deserialize("edge", edge);
                                            net_.addLink(edge.toLink(net_));
                                        },
                                        [&](const command::RemoveLink& update) {
                                            std::stringstream is{update.data};
                                            auto d = wm_.createWorkspaceDeserializer(is, "");
                                            NetworkEdge edge;
                                            d.deserialize("edge", edge);
                                            net_.removeLink(edge.toLink(net_));
                                        },

                                        [&](const command::Update& update) {
                                            std::stringstream is{update.data};
                                            auto d = wm_.createWorkspaceDeserializer(is, "");
                                            std::vector<std::string> paths;
                                            d.deserialize("paths", paths);

                                            std::vector<Property*> modifiedProps;
                                            modifiedProps.reserve(paths.size());

                                            for (auto& path : paths) {
                                                modifiedProps.push_back(net_.getProperty(path));
                                            }
                                            d.deserialize("modified", modifiedProps);
                                        },
                                        [&](const command::Stats& stats) { onStats(stats.show); },
                                        [&](const command::SelectCanvas& selection) {
                                            if (selection.identifier.empty()) {
                                                util::clearSGCTCanvas(net_);
                                                return;
                                            }
                                            auto* canvas = dynamic_cast<CanvasProcessor*>(
                                                net_.getProcessorByIdentifier(selection.identifier));
                                            if (!canvas) {
                                                throw Exception(SourceContext{},
                                                                "SGCT canvas '{}' not found",
                                                                selection.identifier);
                                            }
                                            util::selectSGCTCanvas(net_, *canvas);
                                        },
                                        [&](const command::Brush& brush) {
                                            auto* manager = resolveBrushingManager(
                                                net_, brush.managerPath);
                                            if (!manager) {
                                                log::warn(
                                                    "SGCT brush sync: manager not found for "
                                                    "port '{}'",
                                                    brush.managerPath);
                                                return;
                                            }
                                            manager->brush(
                                                static_cast<BrushingAction>(brush.action),
                                                BrushingTarget{brush.target},
                                                BitSet::fromBytes(brush.bitmap), brush.source);
                                        },
                                        [&](const command::ClearBrush& clear) {
                                            auto* manager = resolveBrushingManager(
                                                net_, clear.managerPath);
                                            if (!manager) {
                                                log::warn(
                                                    "SGCT brush sync: manager not found for "
                                                    "port '{}'",
                                                    clear.managerPath);
                                                return;
                                            }
                                            manager->clearIndices(
                                                static_cast<BrushingAction>(clear.action),
                                                BrushingTarget{clear.target});
                                        }},

                       command);
        } catch (const Exception& e) {
            util::log(e.getContext(), e.getMessage(), LogLevel::Error);
        }
    }
}

}  // namespace inviwo
