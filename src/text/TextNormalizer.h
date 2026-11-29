// SPDX-License-Identifier: MIT
#pragma once

#include <string>
#include <vector>

namespace earthvo {

struct Clause {
    std::string text;        // UTF-8, whitespace normalized
    std::string punctuation; // trailing sentence punctuation, may be empty
};

// Full-width -> half-width, whitespace collapsing and clause splitting.
// The returned clauses are safe to feed to a G2P backend one at a time.
std::vector<Clause> SplitClauses(const std::wstring& input);

bool ContainsChinese(const std::wstring& text);

} // namespace earthvo
