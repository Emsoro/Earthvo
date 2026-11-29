// SPDX-License-Identifier: MIT
#pragma once

#include "WavReader.h"

#include <string>
#include <vector>

namespace earthvo {

struct VoiceprintAudio {
    std::vector<float> pcm; // interleaved target-rate stereo
    int sampleRate = 48000;
    int channels = 2;
    int frameCount = 0;
    double durationSeconds = 0.0;
};

// Validates a 3-10 second reference clip and converts mono/stereo PCM to the
// sample rate/channel layout expected by MOSS audio tokenizer encode.
bool PrepareVoiceprintAudio(const WavData& input, int targetRate, int targetChannels,
                            VoiceprintAudio& out, std::string* error = nullptr);

} // namespace earthvo
