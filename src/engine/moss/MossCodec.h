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

    // 48 kHz stereo float PCM -> RVQ prompt frames for voice cloning.
    bool Encode(const std::vector<float>& pcm, int sampleRate, int channels,
                std::vector<std::vector<int32_t>>& frames, std::string* error = nullptr);

    int SampleRate() const { return sampleRate_; }
    int Channels() const { return channels_; }

private:
    std::unique_ptr<OrtSession> encode_;
    std::unique_ptr<OrtSession> decode_;
    std::vector<std::string> encodeInputNames_{"waveform", "input_lengths"};
    std::vector<std::string> encodeOutputNames_{"audio_codes", "audio_code_lengths"};
    int sampleRate_ = 48000;
    int channels_ = 2;
    int numQuantizers_ = 16;
};

} // namespace earthvo
