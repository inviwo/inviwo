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

#include <modules/hdf5/hdf5settings.h>
#include <modules/hdf5/hdf5chunkedread.h>

#include <inviwo/core/properties/constraintbehavior.h>
#include <inviwo/core/properties/invalidationlevel.h>
#include <inviwo/core/properties/propertysemantics.h>
#include <inviwo/core/util/logcentral.h>

#include <algorithm>
#include <string>
#include <thread>

#include <fmt/format.h>

#include <warn/push>
#include <warn/ignore/all>
#include <hdf5.h>
#include <warn/pop>

// A macro is needed since it selects whether H5TSset_internal_threads, which only exists in
// recent HDF5 versions, is compiled at all. A constexpr constant would still have to compile it.
// NOLINTBEGIN(cppcoreguidelines-macro-usage)
#if defined(H5_HAVE_THREADS) && H5_VERSION_GE(2, 3, 0)
#define IVW_HDF5_INTERNAL_THREADS 1
#else
#define IVW_HDF5_INTERNAL_THREADS 0
#endif
// NOLINTEND(cppcoreguidelines-macro-usage)

namespace inviwo::hdf5 {

namespace {

int defaultThreads() {
    // The direct chunk reader scales to many cores. The HDF5 internal pool does not scale beyond
    // ~8 threads, but is only used as a fallback.
    return static_cast<int>(std::clamp(std::thread::hardware_concurrency(), 1u, 32u));
}

}  // namespace

bool supportsInternalThreads() { return IVW_HDF5_INTERNAL_THREADS != 0; }

bool setInternalThreads(unsigned threads) {
    setDecodeThreads(std::max(1u, threads));
#if IVW_HDF5_INTERNAL_THREADS
    return H5TSset_internal_threads(threads) >= 0;
#else
    return false;
#endif
}

HDF5Settings::HDF5Settings()
    : Settings("HDF5")
    , internalThreads_("internalThreads", "Decompression Threads",
                       "Number of threads used to decompress chunks concurrently, both by the "
                       "direct chunk reader and by HDF5 within a single read (HDF5 >= 2.3.0). "
                       "0 or 1 disables the HDF5 internal thread pool."_help,
                       defaultThreads(), {0, ConstraintBehavior::Immutable},
                       {256, ConstraintBehavior::Editable}, 1, InvalidationLevel::Valid,
                       PropertySemantics::Text)
    , directChunkRead_("directChunkRead", "Direct Chunk Reading",
                       "Read chunked, shuffle/deflate compressed datasets directly from the file "
                       "with large sequential reads and parallel decompression, bypassing the "
                       "HDF5 library for the bulk of the data. Falls back to HDF5 for datasets "
                       "that need type conversion or use other filters."_help,
                       true, InvalidationLevel::Valid) {

    addProperties(internalThreads_, directChunkRead_);

    load();
}

void HDF5Settings::apply() const {
    setDirectChunkRead(directChunkRead_.get());
    const auto threads = static_cast<unsigned>(std::max(0, internalThreads_.get()));
    const bool internal = setInternalThreads(threads);
    std::string internalStatus;
    if (!supportsInternalThreads()) {
        internalStatus = "not available";
    } else if (!internal) {
        internalStatus = "failed";
    } else if (threads > 1) {
        internalStatus = fmt::to_string(threads);
    } else {
        internalStatus = "disabled";
    }
    log::info("HDF5: direct chunk reading {}, {} decode threads, HDF5 internal threads {}",
              directChunkRead_.get() ? "enabled" : "disabled", decodeThreads(), internalStatus);
}

}  // namespace inviwo::hdf5
