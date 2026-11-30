// SPDX-License-Identifier: Apache-2.0
#include "ZhG2P.h"

#include "EspeakG2P.h"
#include "ModelPaths.h"
#include "Utf8.h"

#include <windows.h>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace earthvo {
namespace {

bool LoadText(const wchar_t* resourceType, int resourceId,
              const wchar_t* relativeFallback, std::string& out) {
    HMODULE module = GetModuleHandleW(nullptr);
    if (HRSRC resource = FindResourceW(module, MAKEINTRESOURCEW(resourceId), resourceType)) {
        if (HGLOBAL global = LoadResource(module, resource)) {
            const char* data = static_cast<const char*>(LockResource(global));
            const DWORD size = SizeofResource(module, resource);
            if (data && size > 0) {
                out.assign(data, data + size);
                return true;
            }
        }
    }

    wchar_t modulePath[MAX_PATH] = {};
    GetModuleFileNameW(module, modulePath, MAX_PATH);
    std::filesystem::path dir = std::filesystem::path(modulePath).parent_path();
    for (int depth = 0; depth < 6 && !dir.empty(); ++depth) {
        const std::filesystem::path candidate = dir / relativeFallback;
        std::error_code ignored;
        if (std::filesystem::exists(candidate, ignored)) {
            std::ifstream file(candidate, std::ios::binary);
            if (file) {
                out.assign(std::istreambuf_iterator<char>(file),
                           std::istreambuf_iterator<char>());
                return true;
            }
        }
        const std::filesystem::path parent = dir.parent_path();
        if (parent == dir) break;
        dir = parent;
    }
    return false;
}

bool IsChinese(wchar_t ch) {
    return (ch >= 0x3400 && ch <= 0x4DBF) || (ch >= 0x4E00 && ch <= 0x9FFF) ||
           (ch >= 0xF900 && ch <= 0xFAFF);
}

wchar_t NormalizePunctuation(wchar_t ch) {
    switch (ch) {
    case L'，': case L'、': return L',';
    case L'。': return L'.';
    case L'！': return L'!';
    case L'？': return L'?';
    case L'；': return L';';
    case L'：': return L':';
    case L'“': case L'”': case L'「': case L'」': return L'"';
    case L'（': return L'(';
    case L'）': return L')';
    default: return 0;
    }
}

std::pair<std::wstring, int> SplitTone(const std::wstring& pinyin) {
    if (pinyin.empty()) return {};
    const wchar_t last = pinyin.back();
    if (last >= L'1' && last <= L'5') {
        return {pinyin.substr(0, pinyin.size() - 1), last - L'0'};
    }
    return {pinyin, 5};
}

std::string WithTone(const std::wstring& base, int tone) {
    return WideToUtf8(base + static_cast<wchar_t>(L'0' + tone));
}

} // namespace

ZhG2P& ZhG2P::Instance() {
    static ZhG2P instance;
    return instance;
}

bool ZhG2P::EnsureLoaded(std::string* error) {
    if (loaded_) return true;
    usingBopomofo_ = ResolveModelPaths().kokoroRoot.find(L"v1.1") != std::wstring::npos;

    std::string pinyinText;
    std::string phoneText;
    const int phoneResource = usingBopomofo_ ? 3 : 2;
    const wchar_t* phoneFallback = usingBopomofo_
                                       ? L"src/assets/zh/pinyin_bopomofo.tsv"
                                       : L"src/assets/zh/pinyin_ipa.tsv";
    if (!LoadText(L"G2PDATA", 1, L"src/assets/zh/pinyin.tsv", pinyinText) ||
        !LoadText(L"G2PDATA", phoneResource, phoneFallback, phoneText)) {
        if (error) *error = "无法加载中文 G2P 数据表";
        return false;
    }
    std::istringstream pinyinStream(pinyinText);
    std::string line;
    while (std::getline(pinyinStream, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        const size_t tab = line.find('\t');
        if (tab == std::string::npos || tab + 1 >= line.size()) continue;
        const std::string key = line.substr(0, tab);
        const std::string value = line.substr(tab + 1);
        const auto wideKey = Utf8ToWide(key);
        if (wideKey.size() != 1 || key == value) continue;
        charToPinyin_[wideKey[0]] = Utf8ToWide(value);
    }

    std::istringstream phoneStream(phoneText);
    while (std::getline(phoneStream, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        const size_t tab = line.find('\t');
        if (tab == std::string::npos || tab + 1 >= line.size()) continue;
        if (usingBopomofo_) {
            pinyinToBopomofo_[line.substr(0, tab)] = Utf8ToWide(line.substr(tab + 1));
        } else {
            pinyinToIpa_[line.substr(0, tab)] = Utf8ToWide(line.substr(tab + 1));
        }
    }

    loaded_ = !charToPinyin_.empty() &&
              (usingBopomofo_ ? !pinyinToBopomofo_.empty() : !pinyinToIpa_.empty());
    if (!loaded_ && error) *error = "中文 G2P 数据表为空";
    return loaded_;
}

std::wstring ZhG2P::Phonemize(const std::wstring& text, EspeakG2P* english,
                              std::string* error) {
    if (!EnsureLoaded(error)) return {};
    std::vector<Syllable> syllables;
    std::vector<std::wstring> pieces;
    std::vector<std::pair<size_t, size_t>> syllableSlots;
    std::string latin;

    auto flushLatin = [&]() {
        if (latin.empty() || english == nullptr || !english->Ready()) {
            latin.clear();
            return;
        }
        std::string g2pError;
        const std::string ipa = english->Phonemize(latin, &g2pError);
        if (!ipa.empty()) pieces.push_back(Utf8ToWide(ipa));
        latin.clear();
    };

    for (wchar_t ch : text) {
        if (IsChinese(ch)) {
            flushLatin();
            const auto it = charToPinyin_.find(ch);
            if (it == charToPinyin_.end()) continue;
            auto [base, tone] = SplitTone(it->second);
            syllableSlots.push_back({pieces.size(), syllables.size()});
            pieces.emplace_back();
            syllables.push_back({base, tone});
            continue;
        }
        const wchar_t punctuation = NormalizePunctuation(ch);
        if (punctuation != 0) {
            flushLatin();
            pieces.emplace_back(1, punctuation);
            continue;
        }
        if (ch == L' ' || ch == L'\n' || ch == L'\t') {
            flushLatin();
            continue;
        }
        latin += WideToUtf8(std::wstring(1, ch));
    }
    flushLatin();
    // Conservative tone sandhi: third-tone pairs and 不/一 before fourth tone.
    for (size_t i = 0; i + 1 < syllables.size(); ++i) {
        if (syllables[i].tone == 3 && syllables[i + 1].tone == 3) {
            syllables[i].tone = 2;
        }
        if ((syllables[i].base == L"bu" || syllables[i].base == L"yi") &&
            syllables[i + 1].tone == 4) {
            syllables[i].tone = 2;
        }
    }
    for (const auto& [pieceIndex, syllableIndex] : syllableSlots) {
        const auto& syllable = syllables[syllableIndex];
        const std::string key = WithTone(syllable.base, syllable.tone);
        if (usingBopomofo_) {
            const auto it = pinyinToBopomofo_.find(key);
            if (it != pinyinToBopomofo_.end()) {
                pieces[pieceIndex] = it->second;
            }
        } else {
            const auto it = pinyinToIpa_.find(key);
            if (it != pinyinToIpa_.end()) {
                pieces[pieceIndex] = it->second;
            }
        }
    }
    std::wstring result;
    for (const auto& piece : pieces) result += piece;
    return result;
}

} // namespace earthvo
