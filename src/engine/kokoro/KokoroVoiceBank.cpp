// SPDX-License-Identifier: MIT
#include "KokoroVoiceBank.h"

#include "ModelPaths.h"
#include "Utf8.h"

#include <cctype>
#include <cstring>
#include <fstream>
#include <iterator>

namespace earthvo {
namespace {

bool IsSafeVoiceName(const std::string& voice) {
    if (voice.empty() || voice.size() > 64) return false;
    for (char ch : voice) {
        if (!(std::isalnum(static_cast<unsigned char>(ch)) || ch == '_' || ch == '-'))
            return false;
    }
    return true;
}

} // namespace

const float* KokoroVoiceBank::GetStyle(const std::string& voice, size_t tokenCount,
                                       std::string* error) {
    if (!IsSafeVoiceName(voice)) {
        if (error) *error = "音色名称无效";
        return nullptr;
    }

    auto found = cache_.find(voice);
    if (found == cache_.end()) {
        std::ifstream file(JoinPath(directory_, Utf8ToWide(voice) + L".bin"),
                           std::ios::binary);
        if (!file) {
            if (error) *error = "找不到音色文件：" + voice;
            return nullptr;
        }
        std::vector<unsigned char> bytes((std::istreambuf_iterator<char>(file)),
                                         std::istreambuf_iterator<char>());
        constexpr size_t styleFloats = 256;
        if (bytes.empty() || bytes.size() % (styleFloats * sizeof(float)) != 0) {
            if (error) *error = "音色文件大小无效：" + voice;
            return nullptr;
        }
        std::vector<float> values(bytes.size() / sizeof(float));
        std::memcpy(values.data(), bytes.data(), bytes.size());
        found = cache_.emplace(voice, std::move(values)).first;
    }

    constexpr size_t styleFloats = 256;
    const size_t entries = found->second.size() / styleFloats;
    if (tokenCount >= entries) {
        if (error) *error = "音色 style 索引越界";
        return nullptr;
    }
    return found->second.data() + tokenCount * styleFloats;
}

} // namespace earthvo
