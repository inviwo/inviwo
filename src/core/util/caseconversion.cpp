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

#include <inviwo/core/util/caseconversion.h>
#include <inviwo/core/util/strbuffer.h>
#include <inviwo/core/util/stringconversion.h>

#include <cctype>
#include <algorithm>
#include <ranges>
#include <array>

namespace inviwo {

std::string dotSeparatedToPascalCase(std::string_view s) {
    std::string res;
    res.reserve(s.size());
    util::forEachStringPart(s, ".", [&](std::string_view elem) {
        if (!elem.empty()) res += static_cast<char>(std::toupper(elem[0]));
        if (elem.size() > 1) res += elem.substr(1);
    });
    return res;
}

void camelCaseToHeader(std::string_view s, std::string& dest) {
    if (s.empty()) return;

    const auto first = dest.size();
    char previous = ' ';
    for (const auto c : s) {
        if (previous != ' ' && std::isalpha(c) && std::tolower(previous) == previous &&
            std::toupper(c) == c) {
            dest.push_back(' ');
        }
        dest.push_back(c);
        previous = c;
    }
    dest[first] = static_cast<char>(std::toupper(dest[first]));
}

std::string camelCaseToHeader(std::string_view s) {
    if (s.empty()) return {};

    std::string res;
    res.reserve(s.size() + 3);
    camelCaseToHeader(s, res);
    return res;
}

namespace {
struct SameWhitespaceClass {
    bool operator()(char lhs, char rhs) const noexcept {
        return std::isspace(lhs) == std::isspace(rhs);
    }
};

struct IsAsciiAlpha {
    bool operator()(char c) const noexcept { return std::isalpha(c) != 0; }
};

struct IsAsciiUpperAlpha {
    bool operator()(char c) const noexcept { return std::isupper(c) != 0; }
};

using namespace std::string_view_literals;
constexpr std::array minorWords = {"a"sv,   "an"sv,  "the"sv, "for"sv, "and"sv, "nor"sv, "but"sv,
                                   "or"sv,  "yet"sv, "so"sv,  "as"sv,  "at"sv,  "by"sv,  "ere"sv,
                                   "in"sv,  "mid"sv, "of"sv,  "off"sv, "on"sv,  "out"sv, "per"sv,
                                   "qua"sv, "to"sv,  "up"sv,  "via"sv};

}  // namespace

namespace util {

// NOLINTNEXTLINE(readability-function-cognitive-complexity)
std::string titleCase(std::string_view s) {
    std::string result{s};
    bool firstLetterInInput = true;

    for (auto chunk : result | std::views::chunk_by(SameWhitespaceClass{})) {
        if (std::isspace(*chunk.begin())) continue;

        const auto first = std::ranges::find_if(chunk, IsAsciiAlpha{});
        if (first == chunk.end()) continue;

        const auto last = std::ranges::find_if(chunk | std::views::reverse, IsAsciiAlpha{});
        const auto letters = std::ranges::subrange(first, last.base());

        std::string word;
        for (const char c : letters) {
            if (std::isalpha(c) == 0) break;
            word += static_cast<char>(std::tolower(c));
        }

        const bool minorWord = std::ranges::all_of(letters, IsAsciiAlpha{}) &&
                               std::ranges::find(minorWords, word) != minorWords.end();
        const bool allUppercase = std::ranges::all_of(letters, IsAsciiUpperAlpha{});

        if (allUppercase && !minorWord) continue;

        bool firstLetterInWord = true;
        char previous = '\0';
        for (char& c : chunk) {
            if (std::isalpha(c)) {
                if (firstLetterInInput) {
                    c = static_cast<char>(std::toupper(c));
                    firstLetterInInput = false;
                } else if (minorWord) {
                    c = static_cast<char>(std::tolower(c));
                } else if (previous != '\'' && previous != '-') {
                    c = static_cast<char>(firstLetterInWord ? std::toupper(c) : std::tolower(c));
                }
                firstLetterInWord = false;
            }
            previous = c;
        }
    }

    return result;
}

}  // namespace util

}  // namespace inviwo
