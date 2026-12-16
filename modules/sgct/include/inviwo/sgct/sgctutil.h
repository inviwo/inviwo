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

#include <sgct/sgct.h>

#include <span>

namespace inviwo {
class CanvasProcessor;
class ProcessorNetwork;
}

namespace inviwo::util {

IVW_MODULE_SGCT_API bool isSGCTCanvas(const CanvasProcessor& canvas);
IVW_MODULE_SGCT_API CanvasProcessor* getSGCTCanvas(std::span<CanvasProcessor* const> canvases);
IVW_MODULE_SGCT_API void selectSGCTCanvas(ProcessorNetwork& network, CanvasProcessor& canvas);
IVW_MODULE_SGCT_API void clearSGCTCanvas(ProcessorNetwork& network);

inline auto sgctToInviwo(sgct::Log::Level level) -> inviwo::LogLevel {
    switch (level) {
        case sgct::Log::Level::Error:   return inviwo::LogLevel::Error;
        case sgct::Log::Level::Warning: return inviwo::LogLevel::Warn;
        case sgct::Log::Level::Info:    [[fallthrough]];
        case sgct::Log::Level::Debug:   return inviwo::LogLevel::Info;
    }
    return inviwo::LogLevel::Info;
}

}  // namespace inviwo::util
