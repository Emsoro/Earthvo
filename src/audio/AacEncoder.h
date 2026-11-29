// SPDX-License-Identifier: MIT
#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace earthvo {

// Minimal AAC-LC writer for .m4a using Media Foundation. Kept behind pImpl so
// the ViewModel and smoke tests do not need MF headers.
class AacEncoder final {
public:
    AacEncoder();
    ~AacEncoder();

    bool Initialize(const std::wstring& path, int sampleRate, int channels,
                    int bitrateKbps, std::string* error = nullptr);
    bool EncodePcm16(const std::vector<int16_t>& pcm, std::string* error = nullptr);
    bool Finalize(std::string* error = nullptr);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace earthvo
