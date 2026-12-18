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

#include <inviwo/sgct/sgctmodule.h>
#include <inviwo/core/common/inviwoapplication.h>
#include <inviwo/core/common/moduleaction.h>
#include <inviwo/core/processors/canvasprocessor.h>
#include <inviwo/core/util/logcentral.h>
#include <inviwo/core/network/processornetwork.h>
#include <inviwo/core/network/workspacemanager.h>
#include <inviwo/core/io/serialization/deserializer.h>
#include <inviwo/core/io/serialization/serializer.h>
#include <inviwo/core/network/lambdanetworkvisitor.h>
#include <inviwo/core/properties/cameraproperty.h>
#include <inviwo/core/properties/optionproperty.h>
#include <inviwo/core/datastructures/camera/perspectivecamera.h>
#include <inviwo/sgct/datastructures/sgctcamera.h>
#include <inviwo/sgct/sgctutil.h>
#include <inviwo/sgct/io/communication.h>
#include <inviwo/sgct/networksyncmanager.h>
#include <inviwo/sgct/sgctsettings.h>

#include <thread>
#include <atomic>

#include <sgct/sgct.h>

namespace inviwo {

class SGCTWrapper {
public:
    SGCTWrapper(ProcessorNetwork& net, std::string_view configFile, SGCTSettings* settings)
        : syncServer_{net, settings}
        , terminate_{false}
        , runner_{&SGCTWrapper::run, this, configFile} {

        if (settings) {
            showSGCTStatisticsOverlayCallbackHandle_ =
                settings->showSGCTStatisticsOverlay.onChangeScoped([this, settings]() {
                    syncServer_.showStats(settings->showSGCTStatisticsOverlay.get());
                });
        }
    }

    SGCTWrapper(const SGCTWrapper&) = delete;
    SGCTWrapper& operator=(const SGCTWrapper&) = delete;

    SGCTWrapper(SGCTWrapper&&) = delete;
    SGCTWrapper& operator=(SGCTWrapper&&) = delete;

    ~SGCTWrapper() {
        terminate_ = true;
        runner_.join();
    }

    void selectCanvas(std::string_view identifier) { syncServer_.selectCanvas(identifier); }

private:
    void run(std::string_view configFile) {
        sgct::Log::instance().setLogToConsole(false);
        sgct::Log::instance().setLogCallback([](sgct::Log::Level level, std::string_view message) {
            LogCentral::getPtr()->log("SGCT", util::sgctToInviwo(level),
                                      inviwo::LogAudience::Developer, "", "", 0, message);
        });

        try {
            const sgct::Configuration config{
                .configFilename = std::string{configFile},
                .logLevel = sgct::Log::Level::Debug,
            };
            const auto cluster = sgct::readConfig(std::filesystem::path{configFile});

            current_ = this;
            const inviwo::util::OnScopeExit clearCurrent{[]() { current_ = nullptr; }};
            const sgct::Engine::Callbacks callbacks{.preSync =
                                                        []() {
                                                            if (current_->terminate_) {
                                                                sgct::Engine::instance().terminate();
                                                            }
                                                        },
                                                    .encode = []() -> std::vector<std::byte> {
                                                        return current_->syncServer_
                                                            .getEncodedCommandsAndClear();
                                                    }

            };

            log::info("Start Engine");
            const inviwo::util::OnScopeExit closeEngine{[]() { sgct::Engine::destroy(); }};
            sgct::Engine::create(cluster, callbacks, config);

            for (const auto& win : sgct::Engine::instance().windows()) {
                win->setRenderWhileHidden(true);
                win->setVisible(false);
            }

            sgct::Engine::instance().exec();
        } catch (const std::exception& e) {
            log::exception(e);
        }
    }

    NetworkSyncServer syncServer_;
    // SGCT invokes these callbacks on its engine thread and provides no user data.
    inline static thread_local SGCTWrapper* current_ = nullptr;
    std::atomic<bool> terminate_;
    std::thread runner_;
    std::shared_ptr<std::function<void()>> showSGCTStatisticsOverlayCallbackHandle_;
};

SGCTModule::SGCTModule(InviwoApplication* app)
    : InviwoModule(app, "sgct")
    , settings{}
    , configFileArg_{"",    "config", "Path to the SGCT configuration file to use",
                     false, "path",   "SGCT json config file"}
    , argHolder_{app, configFileArg_,
                 [this, app]() {
                     sgctWrapper_ = std::make_unique<SGCTWrapper>(
                         *app->getProcessorNetwork(), configFileArg_.getValue(), &settings);
                 },
                 10} {

    registerCamera<SGCTCamera>(SGCTCamera::classIdentifier);
    registerSettings(&settings);

    setCamerasToSGCTHandle_ =
        std::make_shared<std::function<void(ProcessorNetwork&)>>([](ProcessorNetwork& net) {
            LambdaNetworkVisitor visitor{[](Property& p) {
                if (auto* camera = dynamic_cast<CameraProperty*>(&p)) {
                    if (camera->get().getClassIdentifier() == PerspectiveCamera::classIdentifier) {
                        camera->setCamera(SGCTCamera::classIdentifier);
                    }
                }
            }};
            net.accept(visitor);
        });
    app->addModuleAction({.name = "Use SGCT Camera for all Perspective Cameras",
                          .group = "SGCT",
                          .callback = setCamerasToSGCTHandle_});

    setUniformBackgroundsHandle_ =
        std::make_shared<std::function<void(ProcessorNetwork&)>>([](ProcessorNetwork& net) {
            // Identify the Background processor (basegl module) and its "Uniform color" option
            // by their stable identifiers to avoid a hard dependency on the BaseGL module.
            LambdaNetworkVisitor visitor{[](Processor& p) {
                if (p.getClassIdentifier() == "org.inviwo.Background") {
                    if (auto* style = p.getProperty<BaseOptionProperty>("backgroundStyle")) {
                        style->setSelectedIdentifier("uniformColor");
                    }
                }
            }};
            net.accept(visitor);
        });
    app->addModuleAction({.name = "Use Uniform Color for all Backgrounds",
                          .group = "SGCT",
                          .callback = setUniformBackgroundsHandle_});

    selectCanvasHandle_ = std::make_shared<std::function<void(Processor&)>>(
        [this, app](Processor& processor) {
            auto& canvas = dynamic_cast<CanvasProcessor&>(processor);
            util::selectSGCTCanvas(*app->getProcessorNetwork(), canvas);
            app->getWorkspaceManager()->setModified();
            if (sgctWrapper_) sgctWrapper_->selectCanvas(canvas.getIdentifier());
        });
    app->addModuleAction(
        {.name = "Use as SGCT Canvas",
         .group = "SGCT",
         .callback = selectCanvasHandle_,
         .stateCallback = [app](const Processor& processor) {
             return dynamic_cast<const CanvasProcessor*>(&processor) &&
                            processor.getNetwork() == app->getProcessorNetwork()
                        ? ModuleAction::State::Enabled
                        : ModuleAction::State::Unavailable;
         }});

    canvasSaveHandle_ = app->getWorkspaceManager()->onSave([app](Serializer& serializer) {
        std::string identifier;
        for (auto& processor : app->getProcessorNetwork()->processorRange()) {
            if (auto* canvas = dynamic_cast<CanvasProcessor*>(&processor);
                canvas && util::isSGCTCanvas(*canvas)) {
                identifier = canvas->getIdentifier();
                break;
            }
        }
        serializer.serialize("SGCTCanvas", identifier);
    });
    canvasLoadHandle_ = app->getWorkspaceManager()->onLoad([this, app](Deserializer& deserializer) {
        std::string identifier;
        deserializer.deserialize("SGCTCanvas", identifier);
        auto& network = *app->getProcessorNetwork();
        util::clearSGCTCanvas(network);
        if (!identifier.empty()) {
            if (auto* canvas =
                    dynamic_cast<CanvasProcessor*>(network.getProcessorByIdentifier(identifier))) {
                util::selectSGCTCanvas(network, *canvas);
            } else {
                log::warn("SGCT canvas '{}' not found in the workspace", identifier);
                identifier.clear();
            }
        }
        if (sgctWrapper_) sgctWrapper_->selectCanvas(identifier);
    });
}

SGCTModule::~SGCTModule() = default;

}  // namespace inviwo
