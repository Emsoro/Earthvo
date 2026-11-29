// SPDX-License-Identifier: MIT
#include "TextNormalizer.h"

#include "Utf8.h"

#include <cctype>

namespace earthvo {
namespace {

bool IsSentencePunctuation(wchar_t ch) {
    return ch == L'.' || ch == L'!' || ch == L'?' || ch == L';' || ch == L':' ||
           ch == L',' || ch == L'\u3002' || ch == L'\u3001' ||
           ch == L'\uFF01' || ch == L'\uFF1F' || ch == L'\uFF0C' ||
           ch == L'\uFF1B' || ch == L'\uFF1A';
}

wchar_t NormalizeChar(wchar_t ch) {
    if (ch >= 0xFF01 && ch <= 0xFF5E) return static_cast<wchar_t>(ch - 0xFEE0);
    if (ch == 0x3000 || ch == 0x00A0) return L' ';
    if (ch == 0x2018 || ch == 0x2019 || ch == 0x02BC) return L'\'';
    if (ch == 0x2013 || ch == 0x2014) return L'-';
    if (ch == L'\r' || ch == L'\n' || ch == L'\t') return L' ';
    return ch;
}

bool IsIgnored(wchar_t ch) {
    // Kokoro keeps these in its vocabulary, but espeak drops them from IPA;
    // dropping them here keeps the clause text clean.
    return ch == L'"' || ch == L'\u201C' || ch == L'\u201D' ||
           ch == L'(' || ch == L')' || ch == L'\u2026';
}

} // namespace

bool ContainsChinese(const std::wstring& text) {
    for (wchar_t ch : text) {
        const unsigned cp = static_cast<unsigned>(ch);
        if ((cp >= 0x3400 && cp <= 0x4DBF) || (cp >= 0x4E00 && cp <= 0x9FFF) ||
            (cp >= 0xF900 && cp <= 0xFAFF)) {
            return true;
        }
    }
    return false;
}

std::vector<Clause> SplitClauses(const std::wstring& input) {
    std::vector<Clause> result;
    std::wstring current;
    std::wstring punctuation;

    auto flush = [&]() {
        // Trim leading/trailing spaces before UTF-8 conversion.
        size_t begin = 0;
        size_t end = current.size();
        while (begin < end && current[begin] == L' ') ++begin;
        while (end > begin && current[end - 1] == L' ') --end;
        if (end > begin) {
            Clause clause;
            clause.text = WideToUtf8(current.substr(begin, end - begin));
            clause.punctuation = WideToUtf8(punctuation);
            result.push_back(std::move(clause));
        }
        current.clear();
        punctuation.clear();
    };

    for (wchar_t raw : input) {
        const wchar_t ch = NormalizeChar(raw);
        if (IsSentencePunctuation(raw)) {
            if (!punctuation.empty()) flush();
            punctuation.push_back(ch == L'\u3002' ? L'.' :
                                  (ch == L'\u3001' ? L',' : ch));
            flush();
            continue;
        }
        if (IsIgnored(ch)) continue;
        if (ch == L' ' && (!current.empty() && current.back() == L' ')) continue;
        current.push_back(ch);
    }
    flush();
    return result;
}

} // namespace earthvo
