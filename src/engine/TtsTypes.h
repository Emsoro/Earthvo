// SPDX-License-Identifier: MIT
#pragma once

#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace earthvo {

struct TtsChunk {
    std::vector<float> pcm; // interleaved float samples
    int sampleRate = 0;
    int channels = 0;
};

struct TtsResult {
    bool ok = false;
    TtsChunk audio;
    double rtf = 0.0;
    std::string error;
};

// One cloned voice produced by MOSS audio tokenizer encode. All text fields
// are UTF-8 so profiles can be persisted and crossed between threads safely.
struct VoiceprintProfile {
    std::string id;
    std::string name;
    std::string sourcePath;
    std::vector<std::vector<int32_t>> promptCodes;
    double durationSeconds = 0.0;
    int sampleRate = 48000;
    int channels = 2;
    int promptFrameCount = 0;
    int numQuantizers = 16;
    bool consent = false;
};

using ProgressCallback = std::function<void(int percent)>;
using CancelFlag = std::shared_ptr<std::atomic<bool>>;

} // namespace earthvo
