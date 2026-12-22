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

#include <inviwo/sgct/sgctutil.h>

#include <inviwo/core/metadata/metadata.h>
#include <inviwo/core/network/processornetwork.h>
#include <inviwo/core/processors/canvasprocessor.h>
#include <inviwo/core/util/exception.h>

#include <algorithm>

namespace inviwo::util {

namespace {
constexpr std::string_view canvasKey = "org.inviwo.sgct.selectedCanvas";
}

bool isSGCTCanvas(const CanvasProcessor& canvas) {
    return canvas.getMetaData<BoolMetaData>(canvasKey, false);
}

CanvasProcessor* getSGCTCanvas(std::span<CanvasProcessor* const> canvases) {
    const auto selected = std::ranges::find_if(
        canvases, [](const CanvasProcessor* canvas) { return isSGCTCanvas(*canvas); });
    return selected != canvases.end() ? *selected : (canvases.empty() ? nullptr : canvases.front());
}

void selectSGCTCanvas(ProcessorNetwork& network, CanvasProcessor& canvas) {
    if (canvas.getNetwork() != &network) {
        throw Exception("The SGCT canvas must belong to the synchronized processor network");
    }
    clearSGCTCanvas(network);
    canvas.setMetaData<BoolMetaData>(canvasKey, true);
}

void clearSGCTCanvas(ProcessorNetwork& network) {
    for (auto& processor : network.processorRange()) {
        if (auto* other = dynamic_cast<CanvasProcessor*>(&processor)) {
            other->unsetMetaData<BoolMetaData>(canvasKey);
        }
    }
}

}  // namespace inviwo::util
