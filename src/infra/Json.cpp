// SPDX-License-Identifier: MIT
#include "Json.h"

#include <cctype>
#include <cstdlib>

namespace earthvo {
namespace {

class Parser {
public:
    Parser(const std::string& text, std::string* error) : text_(text), error_(error) {}

    std::shared_ptr<Json> Parse() {
        SkipWhitespace();
        auto value = ParseValue();
        SkipWhitespace();
        if (cursor_ != text_.size()) return Fail("JSON 尾部有多余内容");
        return value;
    }

private:
    const std::string& text_;
    std::string* error_ = nullptr;
    size_t cursor_ = 0;

    std::shared_ptr<Json> Fail(const char* message) {
        if (error_) *error_ = message;
        return nullptr;
    }

    void SkipWhitespace() {
        while (cursor_ < text_.size() &&
               std::isspace(static_cast<unsigned char>(text_[cursor_]))) ++cursor_;
    }

    bool Consume(char expected) {
        SkipWhitespace();
        if (cursor_ < text_.size() && text_[cursor_] == expected) {
            ++cursor_;
            return true;
        }
        return false;
    }

    std::shared_ptr<Json> ParseValue() {
        SkipWhitespace();
        if (cursor_ >= text_.size()) return Fail("JSON 意外结束");
        const char ch = text_[cursor_];
        if (ch == '{') return ParseObject();
        if (ch == '[') return ParseArray();
        if (ch == '"') {
            auto node = std::make_shared<Json>();
            node->type_ = Json::Type::String;
            std::string value;
            if (!ParseString(value)) return nullptr;
            node->string_ = std::move(value);
            return node;
        }
        if (ch == 't' || ch == 'f') {
            auto node = std::make_shared<Json>();
            node->type_ = Json::Type::Bool;
            if (text_.compare(cursor_, 4, "true") == 0) {
                node->bool_ = true;
                cursor_ += 4;
            } else if (text_.compare(cursor_, 5, "false") == 0) {
                node->bool_ = false;
                cursor_ += 5;
            } else {
                return Fail("JSON 布尔值无效");
            }
            return node;
        }
        if (ch == 'n') {
            if (text_.compare(cursor_, 4, "null") != 0) return Fail("JSON null 无效");
            cursor_ += 4;
            return std::make_shared<Json>();
        }
        return ParseNumber();
    }

    bool ParseString(std::string& result) {
        if (!Consume('"')) return false;
        while (cursor_ < text_.size()) {
            const char ch = text_[cursor_++];
            if (ch == '"') return true;
            if (ch != '\\') {
                result.push_back(ch);
                continue;
            }
            if (cursor_ >= text_.size()) return false;
            const char escape = text_[cursor_++];
            switch (escape) {
            case 'n': result.push_back('\n'); break;
            case 'r': result.push_back('\r'); break;
            case 't': result.push_back('\t'); break;
            case '"': result.push_back('"'); break;
            case '\\': result.push_back('\\'); break;
            case '/': result.push_back('/'); break;
            case 'u': {
                if (cursor_ + 4 > text_.size()) return false;
                unsigned cp = 0;
                for (int i = 0; i < 4; ++i) {
                    const char digit = text_[cursor_++];
                    cp = (cp << 4) | static_cast<unsigned>(std::isdigit(digit)
                         ? digit - '0' : (digit | 0x20) - 'a' + 10);
                }
                if (cp <= 0x7F) {
                    result.push_back(static_cast<char>(cp));
                } else if (cp <= 0x7FF) {
                    result.push_back(static_cast<char>(0xC0 | (cp >> 6)));
                    result.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
                } else {
                    result.push_back(static_cast<char>(0xE0 | (cp >> 12)));
                    result.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
                    result.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
                }
                break;
            }
            default: return false;
            }
        }
        return false;
    }

    std::shared_ptr<Json> ParseNumber() {
        const size_t start = cursor_;
        while (cursor_ < text_.size()) {
            const char ch = text_[cursor_];
            if (std::isdigit(static_cast<unsigned char>(ch)) || ch == '-' || ch == '+' ||
                ch == '.' || ch == 'e' || ch == 'E') {
                ++cursor_;
            } else {
                break;
            }
        }
        if (start == cursor_) return Fail("JSON 数字无效");
        auto node = std::make_shared<Json>();
        node->type_ = Json::Type::Number;
        node->number_ = std::strtod(text_.substr(start, cursor_ - start).c_str(), nullptr);
        return node;
    }

    std::shared_ptr<Json> ParseArray() {
        if (!Consume('[')) return nullptr;
        auto node = std::make_shared<Json>();
        node->type_ = Json::Type::Array;
        SkipWhitespace();
        if (Consume(']')) return node;
        for (;;) {
            auto item = ParseValue();
            if (!item) return nullptr;
            node->array_.push_back(std::move(item));
            if (Consume(']')) return node;
            if (!Consume(',')) return Fail("JSON 数组缺少逗号");
        }
    }

    std::shared_ptr<Json> ParseObject() {
        if (!Consume('{')) return nullptr;
        auto node = std::make_shared<Json>();
        node->type_ = Json::Type::Object;
        SkipWhitespace();
        if (Consume('}')) return node;
        for (;;) {
            std::string key;
            if (!ParseString(key)) return nullptr;
            if (!Consume(':')) return Fail("JSON 对象缺少冒号");
            auto value = ParseValue();
            if (!value) return nullptr;
            node->object_[std::move(key)] = std::move(value);
            if (Consume('}')) return node;
            if (!Consume(',')) return Fail("JSON 对象缺少逗号");
        }
    }
};

} // namespace

std::shared_ptr<Json> Json::Parse(const std::string& text, std::string* error) {
    Parser parser(text, error);
    return parser.Parse();
}

std::shared_ptr<Json> Json::Get(const std::string& key) const {
    if (type_ != Type::Object) return nullptr;
    const auto found = object_.find(key);
    return found == object_.end() ? nullptr : found->second;
}

std::vector<int32_t> Json::AsIntArray() const {
    std::vector<int32_t> result;
    if (type_ != Type::Array) return result;
    for (const auto& item : array_) result.push_back(item->AsInt());
    return result;
}

std::vector<float> Json::AsFloatArray() const {
    std::vector<float> result;
    if (type_ != Type::Array) return result;
    for (const auto& item : array_) result.push_back(static_cast<float>(item->AsNumber()));
    return result;
}

std::string Json::AsString() const { return type_ == Type::String ? string_ : std::string(); }
bool Json::AsBool() const { return type_ == Type::Bool && bool_; }
int32_t Json::AsInt() const { return static_cast<int32_t>(AsNumber()); }
double Json::AsNumber() const { return type_ == Type::Number ? number_ : 0.0; }

} // namespace earthvo
