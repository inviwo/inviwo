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

#include <inviwo/core/common/inviwocoredefine.h>

#include <fmt/format.h>

#include <iterator>
#include <type_traits>
#include <string_view>

namespace inviwo {

/**
 * @brief A string formating buffer
 * A utility for formatting strings. Uses a stack buffer of 500 chars that will grow on the heap if
 * needed. The StrBuffer is implicitly convertible to a string_view.
 */
struct IVW_CORE_API StrBuffer {
    /**
     * @brief Create an empty StrBuffer
     */
    StrBuffer() = default;

    /**
     * @brief Format args using format into a new StrBuffer
     */
    template <typename... Args>
    explicit StrBuffer(fmt::format_string<Args...> format, Args&&... args) {
        fmt::format_to(std::back_inserter(buff), format, std::forward<Args>(args)...);
    }

    /**
     * @brief Append new content into buffer using format and args
     */
    template <typename... Args>
    StrBuffer& append(fmt::format_string<Args...> format, Args&&... args) {
        fmt::format_to(std::back_inserter(buff), format, std::forward<Args>(args)...);
        return *this;
    }

    /**
     * @brief Clear buffer content and format args using format into buffer.
     */
    template <typename... Args>
    StrBuffer& replace(fmt::format_string<Args...> format, Args&&... args) {
        buff.clear();
        fmt::format_to(std::back_inserter(buff), format, std::forward<Args>(args)...);
        return *this;
    }

    /**
     * @brief Clear the buffer
     */
    void clear() { buff.clear(); }

    /**
     * @brief Check if buffer is empty
     */
    bool empty() const { return buff.size() == 0; }

    /**
     * @brief Get a string_view into the buffer
     */
    std::string_view view() const { return {buff.data(), buff.size()}; }

    /**
     * @brief Implicitly conversion to string_view
     */
    operator std::string_view() const { return {buff.data(), buff.size()}; }

    /**
     * @brief return a null-terminated c-style string. Will always append a '0' at the end of the
     * buffer
     */
    const char* c_str() {
        buff.push_back(0);
        return buff.data();
    }

    fmt::memory_buffer buff;
};

}  // namespace inviwo
