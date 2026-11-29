// SPDX-License-Identifier: MIT
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace earthvo {

// Builds a canonical 44-byte PCM16 RIFF/WAVE buffer.
std::vector<uint8_t> BuildWavPcm16(const std::vector<float>& pcm, int sampleRate,
                                   int channels);

bool WriteWavPcm16(const std::wstring& path, const std::vector<float>& pcm,
                   int sampleRate, int channels, std::string* error = nullptr);

} // namespace earthvo
