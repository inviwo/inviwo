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

#pragma once

#include <modules/hdf5/hdf5moduledefine.h>

#include <inviwo/core/properties/boolproperty.h>
#include <inviwo/core/properties/ordinalproperty.h>
#include <inviwo/core/util/settings/settings.h>

namespace inviwo::hdf5 {

/**
 * Returns true if the linked HDF5 library supports internal multithreading, i.e. it is at least
 * version 2.3.0 and built with thread support.
 */
IVW_MODULE_HDF5_API bool supportsInternalThreads();

/**
 * Set the number of threads used to decompress chunks concurrently, both by the HDF5 library
 * within a single read (see H5TSset_internal_threads, requires HDF5 >= 2.3.0) and by the direct
 * chunk reader (see ChunkedRead). 0 or 1 disables the HDF5 internal thread pool.
 * Must be called while holding Handle::globalMutex().
 * @return false if the HDF5 library does not support internal threads or the call failed. The
 *         direct chunk reader thread count is updated regardless.
 */
IVW_MODULE_HDF5_API bool setInternalThreads(unsigned threads);

class IVW_MODULE_HDF5_API HDF5Settings : public Settings {
public:
    HDF5Settings();

    /**
     * Number of worker threads used to decompress chunks concurrently, see setInternalThreads.
     */
    IntProperty internalThreads_;

    /**
     * Read chunked datasets directly from the file, bypassing the HDF5 library for the bulk of
     * the data, see ChunkedRead.
     */
    BoolProperty directChunkRead_;

    /**
     * Apply the current settings to the HDF5 library. Must be called while holding
     * Handle::globalMutex().
     */
    void apply() const;
};

}  // namespace inviwo::hdf5
