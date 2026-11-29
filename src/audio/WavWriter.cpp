// SPDX-License-Identifier: MIT
#include "WavWriter.h"

#include "Utf8.h"

#include <algorithm>
#include <fstream>

namespace earthvo {

std::vector<uint8_t> BuildWavPcm16(const std::vector<float>& pcm, int sampleRate,
                                   int channels) {
    const size_t dataBytes = pcm.size() * sizeof(int16_t);
    std::vector<uint8_t> bytes;
    bytes.reserve(44 + dataBytes);

    auto appendU32 = [&bytes](uint32_t value) {
        for (int i = 0; i < 4; ++i) bytes.push_back(static_cast<uint8_t>(value >> (i * 8)));
    };
    auto appendU16 = [&bytes](uint16_t value) {
        bytes.push_back(static_cast<uint8_t>(value & 0xFF));
        bytes.push_back(static_cast<uint8_t>(value >> 8));
    };

    const uint16_t blockAlign = static_cast<uint16_t>(channels * sizeof(int16_t));
    const uint32_t byteRate = static_cast<uint32_t>(sampleRate) * blockAlign;

    bytes.insert(bytes.end(), {'R', 'I', 'F', 'F'});
    appendU32(static_cast<uint32_t>(36 + dataBytes));
    bytes.insert(bytes.end(), {'W', 'A', 'V', 'E'});
    bytes.insert(bytes.end(), {'f', 'm', 't', ' '});
    appendU32(16);
    appendU16(1); // PCM
    appendU16(static_cast<uint16_t>(channels));
    appendU32(static_cast<uint32_t>(sampleRate));
    appendU32(byteRate);
    appendU16(blockAlign);
    appendU16(16);
    bytes.insert(bytes.end(), {'d', 'a', 't', 'a'});
    appendU32(static_cast<uint32_t>(dataBytes));

    for (float sample : pcm) {
        const float clamped = std::clamp(sample, -1.0f, 1.0f);
        const int16_t value = clamped >= 0.0f
            ? static_cast<int16_t>(clamped * 32767.0f)
            : static_cast<int16_t>(clamped * 32768.0f);
        appendU16(static_cast<uint16_t>(value));
    }
    return bytes;
}

bool WriteWavPcm16(const std::wstring& path, const std::vector<float>& pcm,
                   int sampleRate, int channels, std::string* error) {
    const auto bytes = BuildWavPcm16(pcm, sampleRate, channels);
    std::ofstream file(path, std::ios::binary);
    if (!file) {
        if (error) *error = "无法创建 WAV 文件";
        return false;
    }
    file.write(reinterpret_cast<const char*>(bytes.data()),
               static_cast<std::streamsize>(bytes.size()));
    return file.good();
}

} // namespace earthvo
