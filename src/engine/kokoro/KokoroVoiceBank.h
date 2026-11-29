// SPDX-License-Identifier: MIT
#pragma once

#include <string>
#include <unordered_map>
#include <vector>

namespace earthvo {

// Loads Kokoro style vectors (.bin: float32 [N, 1, 256]) on demand.
class KokoroVoiceBank final {
public:
    explicit KokoroVoiceBank(std::wstring voicesDirectory)
        : directory_(std::move(voicesDirectory)) {}

    // Points to 256 contiguous floats, or nullptr when the voice/index is bad.
    const float* GetStyle(const std::string& voice, size_t tokenCount,
                          std::string* error = nullptr);

private:
    std::wstring directory_;
    std::unordered_map<std::string, std::vector<float>> cache_;
};

} // namespace earthvo
