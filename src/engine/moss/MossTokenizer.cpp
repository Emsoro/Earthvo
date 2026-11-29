// SPDX-License-Identifier: MIT
#include "MossTokenizer.h"

#include "Utf8.h"

#include <algorithm>
#include <fstream>
#include <iterator>

namespace earthvo {
namespace {

std::vector<std::string> SplitCodepoints(const std::string& utf8) {
    std::vector<std::string> result;
    size_t cursor = 0;
    while (cursor < utf8.size()) {
        const unsigned char lead = static_cast<unsigned char>(utf8[cursor]);
        size_t length = 1;
        if (lead >= 0xF0) length = 4;
        else if (lead >= 0xE0) length = 3;
        else if (lead >= 0xC0) length = 2;
        result.push_back(utf8.substr(cursor, length));
        cursor += length;
    }
    return result;
}

std::string Utf8Of(uint32_t codepoint) {
    std::string result;
    if (codepoint <= 0x7F) {
        result.push_back(static_cast<char>(codepoint));
    } else if (codepoint <= 0x7FF) {
        result.push_back(static_cast<char>(0xC0 | (codepoint >> 6)));
        result.push_back(static_cast<char>(0x80 | (codepoint & 0x3F)));
    } else if (codepoint <= 0xFFFF) {
        result.push_back(static_cast<char>(0xE0 | (codepoint >> 12)));
        result.push_back(static_cast<char>(0x80 | ((codepoint >> 6) & 0x3F)));
        result.push_back(static_cast<char>(0x80 | (codepoint & 0x3F)));
    } else {
        result.push_back(static_cast<char>(0xF0 | (codepoint >> 18)));
        result.push_back(static_cast<char>(0x80 | ((codepoint >> 12) & 0x3F)));
        result.push_back(static_cast<char>(0x80 | ((codepoint >> 6) & 0x3F)));
        result.push_back(static_cast<char>(0x80 | (codepoint & 0x3F)));
    }
    return result;
}

bool Fail(std::string* error, const char* message) {
    if (error) *error = message;
    return false;
}

} // namespace

bool MossTokenizer::Load(const std::wstring& path, std::string* error) {
    std::ifstream file(path, std::ios::binary);
    if (!file) return Fail(error, "无法打开 moss_spm_vocab.tsv");

    idByPiece_.clear();
    scoreByPiece_.clear();
    std::string line;
    while (std::getline(file, line)) {
        if (line.empty()) continue;
        const size_t first = line.find('\t');
        const size_t second = first == std::string::npos ? std::string::npos
                                                          : line.find('\t', first + 1);
        if (second == std::string::npos) return Fail(error, "词表行格式无效");
        const int32_t id = std::stoi(line.substr(0, first));
        const std::string piece = line.substr(first + 1, second - first - 1);
        const float score = std::stof(line.substr(second + 1));
        idByPiece_[piece] = id;
        scoreByPiece_[piece] = score;
    }
    return !idByPiece_.empty();
}

bool MossTokenizer::Encode(const std::wstring& text, std::vector<int32_t>& ids,
                           std::string* error) const {
    ids.clear();
    if (idByPiece_.empty()) return Fail(error, "MOSS 词表未加载");

    // SentencePiece represents whitespace as U+2581 and prepends one marker.
    std::string normalized;
    const std::string utf8 = WideToUtf8(text);
    for (const auto& piece : SplitCodepoints(utf8)) {
        if (piece == " ") normalized += Utf8Of(0x2581);
        else normalized += piece;
    }
    const std::string marker = Utf8Of(0x2581);
    if (normalized.compare(0, marker.size(), marker) != 0) normalized = marker + normalized;

    std::vector<std::string> pieces = SplitCodepoints(normalized);
    for (auto& piece : pieces) {
        if (idByPiece_.find(piece) != idByPiece_.end()) continue;
        // Byte fallback: <0xHH> pieces are present in the SentencePiece model.
        const std::string original = piece;
        piece.clear();
        for (unsigned char byte : original) {
            static const char* hex = "0123456789ABCDEF";
            std::string fallback = "<0x";
            fallback.push_back(hex[byte >> 4]);
            fallback.push_back(hex[byte & 0x0F]);
            fallback.push_back('>');
            piece += fallback;
        }
    }

    for (;;) {
        float bestScore = -1.0e30f;
        size_t bestIndex = 0;
        std::string bestMerged;
        for (size_t i = 0; i + 1 < pieces.size(); ++i) {
            const std::string merged = pieces[i] + pieces[i + 1];
            const auto found = scoreByPiece_.find(merged);
            if (found == scoreByPiece_.end()) continue;
            if (found->second > bestScore) {
                bestScore = found->second;
                bestIndex = i;
                bestMerged = merged;
            }
        }
        if (bestScore <= -1.0e29f) break;
        pieces[bestIndex] = std::move(bestMerged);
        pieces.erase(pieces.begin() + static_cast<long>(bestIndex + 1));
    }

    for (const auto& piece : pieces) {
        const auto found = idByPiece_.find(piece);
        if (found == idByPiece_.end()) return Fail(error, "BPE 产生未知 piece");
        ids.push_back(found->second);
    }
    return !ids.empty();
}

} // namespace earthvo
