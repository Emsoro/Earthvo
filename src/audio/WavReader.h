// SPDX-License-Identifier: MIT
#pragma once

#include <string>
#include <vector>

namespace earthvo {

struct WavData {
    std::vector<float> pcm; // interleaved, normalized to [-1, 1]
    int sampleRate = 0;
    int channels = 0;
};

// Reads PCM16/PCM24/PCM32/float32 WAV files into normalized float samples.
bool ReadWav(const std::wstring& path, WavData& out, std::string* error = nullptr);

} // namespace earthvo
