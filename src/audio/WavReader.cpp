// SPDX-License-Identifier: MIT
#include "WavReader.h"

#include "Utf8.h"

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <iterator>

namespace earthvo {
namespace {

uint32_t ReadU32(const unsigned char* p) {
    return static_cast<uint32_t>(p[0]) | (static_cast<uint32_t>(p[1]) << 8) |
           (static_cast<uint32_t>(p[2]) << 16) | (static_cast<uint32_t>(p[3]) << 24);
}

uint16_t ReadU16(const unsigned char* p) {
    return static_cast<uint16_t>(p[0] | (static_cast<uint16_t>(p[1]) << 8));
}

bool Fail(std::string* error, const char* message) {
    if (error) *error = message;
    return false;
}

} // namespace

bool ReadWav(const std::wstring& path, WavData& out, std::string* error) {
    std::ifstream file(path, std::ios::binary);
    if (!file) return Fail(error, "无法打开 WAV 文件");

    std::vector<unsigned char> bytes((std::istreambuf_iterator<char>(file)),
                                     std::istreambuf_iterator<char>());
    if (bytes.size() < 44) return Fail(error, "WAV 文件过短");
    if (std::memcmp(bytes.data(), "RIFF", 4) != 0 ||
        std::memcmp(bytes.data() + 8, "WAVE", 4) != 0) {
        return Fail(error, "不是有效的 RIFF/WAVE 文件");
    }

    size_t fmtOffset = 0;
    size_t dataOffset = 0;
    size_t dataSize = 0;
    uint16_t formatTag = 0;
    uint16_t channels = 0;
    uint32_t sampleRate = 0;
    uint16_t bitsPerSample = 0;

    size_t cursor = 12;
    while (cursor + 8 <= bytes.size()) {
        const unsigned char* header = bytes.data() + cursor;
        const uint32_t chunkSize = ReadU32(header + 4);
        const size_t payload = cursor + 8;
        if (payload + chunkSize > bytes.size()) break;
        const unsigned char* body = bytes.data() + payload;

        if (std::memcmp(header, "fmt ", 4) == 0) {
            if (chunkSize < 16) return Fail(error, "WAV fmt 块无效");
            formatTag = ReadU16(body);
            channels = ReadU16(body + 2);
            sampleRate = ReadU32(body + 4);
            bitsPerSample = ReadU16(body + 14);
            if (formatTag == 0xFFFE && chunkSize >= 40) {
                // WAVE_FORMAT_EXTENSIBLE: wValidBitsPerSample + SubFormat GUID.
                formatTag = ReadU16(body + 24);
                bitsPerSample = ReadU16(body + 18);
            }
            fmtOffset = payload;
        } else if (std::memcmp(header, "data", 4) == 0) {
            dataOffset = payload;
            dataSize = chunkSize;
        }

        cursor = payload + chunkSize + (chunkSize & 1U);
    }

    if (fmtOffset == 0 || dataOffset == 0 || dataSize == 0)
        return Fail(error, "WAV 缺少 fmt/data 块");
    if (channels == 0 || sampleRate == 0)
        return Fail(error, "WAV 头部参数无效");

    const bool isPcm = formatTag == 1;
    const bool isFloat = formatTag == 3;
    if (!isPcm && !isFloat) return Fail(error, "不支持的 WAV 编码格式");
    if (bitsPerSample != 16 && bitsPerSample != 24 && bitsPerSample != 32)
        return Fail(error, "仅支持 16/24/32 位 WAV");

    const size_t bytesPerSample = bitsPerSample / 8;
    const size_t frameCount = dataSize / (bytesPerSample * channels);
    out.pcm.clear();
    out.pcm.reserve(frameCount * channels);
    out.sampleRate = static_cast<int>(sampleRate);
    out.channels = channels;

    for (size_t frame = 0; frame < frameCount; ++frame) {
        for (size_t channel = 0; channel < channels; ++channel) {
            const unsigned char* sample = bytes.data() + dataOffset +
                                          (frame * channels + channel) * bytesPerSample;
            float value = 0.0f;
            if (isFloat && bitsPerSample == 32) {
                uint32_t bits = ReadU32(sample);
                std::memcpy(&value, &bits, sizeof(value));
            } else if (bitsPerSample == 16) {
                const int16_t raw = static_cast<int16_t>(
                    static_cast<uint16_t>(ReadU16(sample)));
                value = static_cast<float>(raw) / 32768.0f;
            } else if (bitsPerSample == 24) {
                const uint32_t raw = static_cast<uint32_t>(sample[0]) |
                                     (static_cast<uint32_t>(sample[1]) << 8) |
                                     (static_cast<uint32_t>(sample[2]) << 16);
                int32_t signedValue = static_cast<int32_t>(raw);
                if (raw & 0x800000U) signedValue = static_cast<int32_t>(raw) - 0x1000000;
                value = static_cast<float>(signedValue) / 8388608.0f;
            } else {
                const uint32_t raw = ReadU32(sample);
                const int32_t signedValue = static_cast<int32_t>(raw);
                value = static_cast<float>(signedValue) / 2147483648.0f;
            }
            out.pcm.push_back(std::clamp(value, -1.0f, 1.0f));
        }
    }
    return true;
}

} // namespace earthvo
