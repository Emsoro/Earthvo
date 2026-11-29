// SPDX-License-Identifier: MIT
#pragma once

#include <map>
#include <memory>
#include <string>
#include <vector>

namespace earthvo {

// Minimal JSON reader for model metadata/manifests. Not a general-purpose
// parser: enough for objects, arrays, strings, numbers and booleans.
class Json final {
public:
    enum class Type { Null, Bool, Number, String, Array, Object };

    static std::shared_ptr<Json> Parse(const std::string& text, std::string* error = nullptr);

    Type GetType() const { return type_; }
    bool IsObject() const { return type_ == Type::Object; }
    bool IsArray() const { return type_ == Type::Array; }

    std::shared_ptr<Json> Get(const std::string& key) const;
    const std::vector<std::shared_ptr<Json>>& AsArray() const { return array_; }
    std::vector<int32_t> AsIntArray() const;
    std::vector<float> AsFloatArray() const;
    std::string AsString() const;
    bool AsBool() const;
    int32_t AsInt() const;
    double AsNumber() const;

public: // data members are public so the small parser in Json.cpp can fill them
    Type type_ = Type::Null;
    bool bool_ = false;
    double number_ = 0.0;
    std::string string_;
    std::vector<std::shared_ptr<Json>> array_;
    std::map<std::string, std::shared_ptr<Json>> object_;
};

} // namespace earthvo
