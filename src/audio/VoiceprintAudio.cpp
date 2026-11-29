// SPDX-License-Identifier: MIT
#include "VoiceprintAudio.h"

#include <algorithm>
#include <cmath>

namespace earthvo {
namespace {

bool Fail(std::string* error, const char* message) {
    if (error) *error = message;
    return false;
}

std::vector<float> ResampleChannel(const std::vector<float>& input, int fromRate, int toRate) {
    if (fromRate == toRate) return input;
    const double ratio = static_cast<double>(toRate) / static_cast<double>(fromRate);
    const size_t count = static_cast<size_t>(
        std::floor(static_cast<double>(input.size()) * ratio));
    std::vector<float> output;
    output.reserve(count);
    for (size_t i = 0; i < count; ++i) {
        const double position = static_cast<double>(i) / ratio;
        const size_t left = static_cast<size_t>(std::floor(position));
        const size_t right = std::min(left + 1, input.size() - 1);
        const double fraction = position - static_cast<double>(left);
        output.push_back(static_cast<float>(
            input[left] + (input[right] - input[left]) * fraction));
    }
    return output;
}

} // namespace

bool PrepareVoiceprintAudio(const WavData& input, int targetRate, int targetChannels,
                            VoiceprintAudio& out, std::string* error) {
    if (input.sampleRate <= 0 || input.channels <= 0 || input.pcm.empty())
        return Fail(error, "参考音频为空或头部参数无效");
    if (input.channels != 1 && input.channels != 2)
        return Fail(error, "参考音频仅支持单声道或双声道 WAV");
    if (targetRate <= 0 || targetChannels <= 0)
        return Fail(error, "目标采样参数无效");

    const size_t inputFrames = input.pcm.size() / static_cast<size_t>(input.channels);
    if (inputFrames == 0) return Fail(error, "参考音频没有采样帧");

    const double duration = static_cast<double>(inputFrames) /
                            static_cast<double>(input.sampleRate);
    if (duration < 3.0 || duration > 10.0)
        return Fail(error, "参考音频时长需在 3–10 秒之间");

    std::vector<std::vector<float>> channels(
        static_cast<size_t>(input.channels), std::vector<float>(inputFrames));
    for (size_t frame = 0; frame < inputFrames; ++frame) {
        for (int channel = 0; channel < input.channels; ++channel) {
            channels[static_cast<size_t>(channel)][frame] =
                input.pcm[frame * static_cast<size_t>(input.channels) +
                          static_cast<size_t>(channel)];
        }
    }

    std::vector<std::vector<float>> resampled;
    resampled.reserve(channels.size());
    for (const auto& channel : channels)
        resampled.push_back(ResampleChannel(channel, input.sampleRate, targetRate));
    if (resampled.empty() || resampled.front().empty())
        return Fail(error, "参考音频重采样失败");

    const size_t outputFrames = resampled.front().size();
    out.pcm.clear();
    out.pcm.reserve(outputFrames * static_cast<size_t>(targetChannels));
    for (size_t frame = 0; frame < outputFrames; ++frame) {
        for (int channel = 0; channel < targetChannels; ++channel) {
            const size_t source = resampled.size() == 1
                                      ? 0
                                      : static_cast<size_t>(channel % resampled.size());
            out.pcm.push_back(resampled[source][frame]);
        }
    }
    out.sampleRate = targetRate;
    out.channels = targetChannels;
    out.frameCount = static_cast<int>(outputFrames);
    out.durationSeconds = duration;
    return true;
}

} // namespace earthvo
