// SPDX-License-Identifier: MIT
#pragma once

#include <atomic>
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

using ProgressCallback = std::function<void(int percent)>;
using CancelFlag = std::shared_ptr<std::atomic<bool>>;

} // namespace earthvo
