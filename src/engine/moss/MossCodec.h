// SPDX-License-Identifier: MIT
#pragma once

#include "Json.h"
#include "OrtSession.h"

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace earthvo {

// MOSS-Audio-Tokenizer-Nano: RVQ frames -> 48 kHz stereo float PCM.
class MossCodec final {
public:
    bool Initialize(const std::wstring& codecRoot, const std::shared_ptr<Json>& meta,
                    std::string* error = nullptr);

    bool DecodeFull(const std::vector<std::vector<int32_t>>& frames,
                    std::vector<float>& pcm, std::string* error = nullptr);

    int SampleRate() const { return sampleRate_; }
    int Channels() const { return channels_; }

private:
    std::unique_ptr<OrtSession> decode_;
    int sampleRate_ = 48000;
    int channels_ = 2;
};

} // namespace earthvo
