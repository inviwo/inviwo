/*********************************************************************************
 *
 * Inviwo - Interactive Visualization Workshop
 *
 * Copyright (c) 2014-2026 Inviwo Foundation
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
#include <inviwo/core/util/exception.h>

#include <array>
#include <string>
#include <string_view>
#include <vector>
#include <algorithm>

#include <fmt/format.h>
#include <fmt/ranges.h>

namespace inviwo {

class Tags;

class IVW_CORE_API Tag {
public:
    constexpr Tag() = default;
    constexpr Tag(std::string_view tag) : tag_{0} {
        if (tag.size() < tag_.size() - 2) {
            std::ranges::copy(tag, tag_.begin());
            tag_[31] = static_cast<char>(tag.size());
        } else {
            throw Exception(SourceContext{}, "Tag can only have {} chars. Found {} in {}",
                            tag_.size() - 2, tag.size(), tag);
        }
    }
    constexpr std::string_view getString() const {
        return {tag_.data(), static_cast<size_t>(tag_.back())};
    }

    Tags operator|(const Tag& rhs) const;

    friend constexpr bool operator==(const Tag& lhs, const Tag& rhs) {
        return lhs.getString() == rhs.getString();
    }
    friend constexpr auto operator<=>(const Tag& lhs, const Tag& rhs) {
        return lhs.getString() <=> rhs.getString();
    }

private:
    std::array<char, 32> tag_{};
};

class IVW_CORE_API Tags {
public:
    Tags() = default;

    /*
     * Creates tags from a tag.
     */
    Tags(const Tag& tag);

    /*
     * Creates tags from a vector of tags.
     */
    Tags(std::vector<Tag> tags);

    /*
     * Creates tags from a string. Multiple tags are delimited by ','.
     */
    Tags(std::string_view tags);

    /*
     * Creates tags from a string. Multiple tags are delimited by ','.
     */
    Tags(const std::string& tags);

    /*
     * Creates tags from a string. Multiple tags are delimited by ','.
     */
    Tags(const char* tags);

    /*
     * Assign tags from a string. Multiple tags are delimited by ','.
     */
    Tags& operator=(std::string_view that);

    Tags& addTag(const Tag& t);
    Tags& addTags(const Tags& t);

    size_t size() const;
    bool empty() const;

    std::string getString() const;

    int getMatches(const Tags&) const;

    std::vector<Tag> tags_;

    // pre-defined platform tags
    static constexpr Tag None{};
    static constexpr Tag CPU{"CPU"};
    static constexpr Tag GL{"GL"};
    static constexpr Tag CL{"CL"};
    static constexpr Tag PY{"PY"};
    static constexpr Tag VTK{"VTK"};
    static constexpr Tag TTK{"TTK"};

    friend constexpr bool operator==(const Tags& lhs, const Tags& rhs) {
        return lhs.tags_ == rhs.tags_;
    }
    friend constexpr auto operator<=>(const Tags& lhs, const Tags& rhs) {
        return lhs.tags_ <=> rhs.tags_;
    }

    Tags& operator|=(const Tag& rhs) {
        this->addTag(rhs);
        return *this;
    }
    Tags& operator|=(const Tags& rhs) {
        this->addTags(rhs);
        return *this;
    }

    friend Tags operator|(const Tags& lhs, const Tag& rhs) { return Tags{lhs}.addTag(rhs); }
    friend Tags operator|(const Tag& lhs, const Tags& rhs) { return Tags{lhs}.addTags(rhs); }
    friend Tags operator|(const Tags& lhs, const Tags& rhs) { return Tags{lhs}.addTags(rhs); }
};

namespace util {

IVW_CORE_API Tags getPlatformTags();

IVW_CORE_API Tag getPlatformTag(const Tags& t);

}  // namespace util

}  // namespace inviwo

#ifndef DOXYGEN_SHOULD_SKIP_THIS
template <>
struct fmt::formatter<inviwo::Tag> : fmt::formatter<fmt::string_view> {
    template <typename FormatContext>
    auto format(const inviwo::Tag& tag, FormatContext& ctx) const {
        return fmt::formatter<fmt::string_view>::format(tag.getString(), ctx);
    }
};

template <>
struct fmt::formatter<inviwo::Tags> : fmt::formatter<fmt::string_view> {
    template <typename FormatContext>
    auto format(const inviwo::Tags& tags, FormatContext& ctx) const {
        fmt::memory_buffer buff;
        fmt::format_to(std::back_inserter(buff), "{}", fmt::join(tags.tags_, ", "));
        return fmt::formatter<fmt::string_view>::format(fmt::string_view(buff.data(), buff.size()),
                                                        ctx);
    }
};
#endif
