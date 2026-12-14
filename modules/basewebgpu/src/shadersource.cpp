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

#include <inviwo/basewebgpu/shadersource.h>

#include <inviwo/core/common/inviwoapplication.h>
#include <inviwo/core/common/inviwomodule.h>
#include <inviwo/core/processors/processor.h>
#include <inviwo/core/util/exception.h>

#include <fstream>
#include <iterator>

#ifdef IVW_BASEWEBGPU_EMBED
#include "embeddedwgsl.h"
#endif

namespace inviwo::webgpu {

ShaderSource::ShaderSource(InviwoApplication* app, Processor& owner, std::string_view name)
    : FileObserver{app}, owner_{owner}, label_{"BaseWebGPU/" + std::string{name}} {
#ifdef IVW_BASEWEBGPU_EMBED
    text_ = embeddedSource(name);
#else
    auto* module = app->getModuleByIdentifier("BaseWebGPU");
    if (!module) throw Exception("BaseWebGPU is not loaded");
    path_ = module->getPath() / "wgsl" / name;
    startFileObservation(path_);
#endif
}

std::string_view ShaderSource::source() {
    if (text_.empty()) {
        std::ifstream file{path_, std::ios::binary};
        if (!file) throw Exception(SourceContext{}, "Could not read WGSL file {}", path_.string());
        text_.assign(std::istreambuf_iterator<char>{file}, std::istreambuf_iterator<char>{});
        if (text_.empty()) throw Exception(SourceContext{}, "Empty WGSL file {}", label_);
    }
    return text_;
}

void ShaderSource::fileChanged(const std::filesystem::path&) {
    text_.clear();
    owner_.invalidate(InvalidationLevel::InvalidResources);
}

}  // namespace inviwo::webgpu
