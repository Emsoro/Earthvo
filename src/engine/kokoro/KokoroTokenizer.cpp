// SPDX-License-Identifier: MIT
#include "KokoroTokenizer.h"

#include "Utf8.h"

#include <cctype>
#include <fstream>
#include <iterator>

namespace earthvo {
namespace {

void AppendUtf8(uint32_t codepoint, std::string& out) {
    if (codepoint <= 0x7F) {
        out.push_back(static_cast<char>(codepoint));
    } else if (codepoint <= 0x7FF) {
        out.push_back(static_cast<char>(0xC0 | (codepoint >> 6)));
        out.push_back(static_cast<char>(0x80 | (codepoint & 0x3F)));
    } else if (codepoint <= 0xFFFF) {
        out.push_back(static_cast<char>(0xE0 | (codepoint >> 12)));
        out.push_back(static_cast<char>(0x80 | ((codepoint >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (codepoint & 0x3F)));
    } else {
        out.push_back(static_cast<char>(0xF0 | (codepoint >> 18)));
        out.push_back(static_cast<char>(0x80 | ((codepoint >> 12) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | ((codepoint >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (codepoint & 0x3F)));
    }
}

bool ParseJsonString(const std::string& text, size_t& cursor, std::string& result) {
    if (cursor >= text.size() || text[cursor] != '"') return false;
    ++cursor;
    while (cursor < text.size()) {
        const char ch = text[cursor++];
        if (ch == '"') return true;
        if (ch != '\\') {
            result.push_back(ch);
            continue;
        }
        if (cursor >= text.size()) return false;
        const char escape = text[cursor++];
        switch (escape) {
        case 'n': result.push_back('\n'); break;
        case 'r': result.push_back('\r'); break;
        case 't': result.push_back('\t'); break;
        case '"': result.push_back('"'); break;
        case '\\': result.push_back('\\'); break;
        case '/': result.push_back('/'); break;
        case 'u': {
            if (cursor + 4 > text.size()) return false;
            uint32_t codepoint = 0;
            for (int i = 0; i < 4; ++i) {
                const char digit = text[cursor++];
                codepoint = (codepoint << 4) |
                            static_cast<uint32_t>(std::isdigit(digit) ? digit - '0'
                                                  : (digit | 0x20) - 'a' + 10);
            }
            AppendUtf8(codepoint, result);
            break;
        }
        default: return false;
        }
    }
    return false;
}

void SkipWhitespace(const std::string& text, size_t& cursor) {
    while (cursor < text.size() && std::isspace(static_cast<unsigned char>(text[cursor])))
        ++cursor;
}

bool Fail(std::string* error, const char* message) {
    if (error) *error = message;
    return false;
}

} // namespace

bool KokoroTokenizer::Load(const std::wstring& path, std::string* error) {
    std::ifstream file(path, std::ios::binary);
    if (!file) return Fail(error, "无法打开 tokenizer.json");
    const std::string text((std::istreambuf_iterator<char>(file)),
                           std::istreambuf_iterator<char>());

    const size_t vocabKeyword = text.find("\"vocab\"");
    if (vocabKeyword == std::string::npos) return Fail(error, "tokenizer.json 缺少 vocab");
    size_t cursor = text.find('{', vocabKeyword);
    if (cursor == std::string::npos) return Fail(error, "tokenizer.json vocab 格式错误");
    ++cursor;

    vocabulary_.clear();
    while (cursor < text.size()) {
        SkipWhitespace(text, cursor);
        if (cursor < text.size() && text[cursor] == '}') break;
        std::string token;
        if (!ParseJsonString(text, cursor, token)) return Fail(error, "vocab token 解析失败");
        SkipWhitespace(text, cursor);
        if (cursor >= text.size() || text[cursor] != ':') return Fail(error, "vocab 缺少冒号");
        ++cursor;
        SkipWhitespace(text, cursor);
        const size_t start = cursor;
        while (cursor < text.size() && std::isdigit(static_cast<unsigned char>(text[cursor])))
            ++cursor;
        if (start == cursor) return Fail(error, "vocab id 解析失败");
        const int64_t id = std::stoll(text.substr(start, cursor - start));
        vocabulary_[std::move(token)] = id;
        SkipWhitespace(text, cursor);
        if (cursor < text.size() && text[cursor] == ',') ++cursor;
    }
    return !vocabulary_.empty();
}

bool KokoroTokenizer::TokenId(const std::string& token, int64_t& id) const {
    const auto found = vocabulary_.find(token);
    if (found == vocabulary_.end()) return false;
    id = found->second;
    return true;
}

bool KokoroTokenizer::Encode(const std::string& ipa, std::vector<int64_t>& ids,
                             std::string* error) const {
    ids.clear();
    ids.push_back(0); // leading $

    size_t cursor = 0;
    while (cursor < ipa.size()) {
        const unsigned char lead = static_cast<unsigned char>(ipa[cursor]);
        size_t length = 1;
        if (lead >= 0xF0) length = 4;
        else if (lead >= 0xE0) length = 3;
        else if (lead >= 0xC0) length = 2;
        if (cursor + length > ipa.size()) length = 1;

        const std::string token = ipa.substr(cursor, length);
        cursor += length;
        if (token == " " || token == "\t" || token == "\n") continue;

        const auto found = vocabulary_.find(token);
        if (found != vocabulary_.end()) {
            ids.push_back(found->second);
        }
        // Unknown codepoints are dropped rather than failing the whole clause.
    }

    ids.push_back(0); // trailing $
    if (ids.size() > 512) {
        ids.clear();
        return Fail(error, "文本过长：音素 token 超过 510");
    }
    return true;
}

} // namespace earthvo
