// SPDX-License-Identifier: Apache-2.0
#pragma once

#include <string>
#include <unordered_map>
#include <vector>

namespace earthvo {

class EspeakG2P;

// Compact Mandarin G2P for Kokoro zf_/zm_ voices. Tables are generated from
// pypinyin + misaki at development time and embedded as G2PDATA resources.
// This is a pragmatic subset: per-character pinyin, basic 三声/不/一 sandhi,
// and punctuation normalisation. It is not a full port of misaki's jieba-based
// POS/tone-sandhi pipeline.
class ZhG2P final {
public:
    static ZhG2P& Instance();

    // Returns Kokoro IPA phonemes (already retone'd to arrows) for mixed
    // Chinese/ASCII text. Non-Chinese runs use the existing espeak frontend.
    std::wstring Phonemize(const std::wstring& text, EspeakG2P* english,
                           std::string* error = nullptr);

private:
    ZhG2P() = default;
    bool EnsureLoaded(std::string* error);

    struct Syllable {
        std::wstring base;
        int tone = 0;
    };

    std::unordered_map<wchar_t, std::wstring> charToPinyin_;
    std::unordered_map<std::string, std::wstring> pinyinToIpa_;
    std::unordered_map<std::string, std::wstring> pinyinToBopomofo_;
    bool loaded_ = false;
    bool usingBopomofo_ = false;
};

} // namespace earthvo
