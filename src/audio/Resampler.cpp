// SPDX-License-Identifier: MIT
#include "Resampler.h"

#include <cmath>

namespace earthvo {

std::vector<float> ResampleLinear(const std::vector<float>& input, int fromRate,
                                  int toRate) {
    if (input.empty() || fromRate <= 0 || toRate <= 0 || fromRate == toRate) return input;
    const double ratio = static_cast<double>(toRate) / static_cast<double>(fromRate);
    const size_t outputCount = static_cast<size_t>(
        std::floor(static_cast<double>(input.size()) * ratio));
    std::vector<float> output;
    output.reserve(outputCount);
    for (size_t i = 0; i < outputCount; ++i) {
        const double position = static_cast<double>(i) / ratio;
        const size_t left = static_cast<size_t>(std::floor(position));
        const double fraction = position - static_cast<double>(left);
        const size_t right = left + 1 < input.size() ? left + 1 : left;
        const float a = input[left];
        const float b = input[right];
        output.push_back(static_cast<float>(a + (b - a) * fraction));
    }
    return output;
}

std::vector<float> ResampleInterleaved(const std::vector<float>& input, int channels,
                                       int fromRate, int toRate) {
    if (input.empty() || channels <= 0 || fromRate == toRate) return input;
    if (fromRate <= 0 || toRate <= 0) return {};

    std::vector<std::vector<float>> planes(static_cast<size_t>(channels));
    const size_t frames = input.size() / static_cast<size_t>(channels);
    for (auto& plane : planes) plane.reserve(frames);
    for (size_t frame = 0; frame < frames; ++frame) {
        for (int channel = 0; channel < channels; ++channel) {
            planes[static_cast<size_t>(channel)].push_back(
                input[frame * static_cast<size_t>(channels) + static_cast<size_t>(channel)]);
        }
    }
    for (auto& plane : planes) plane = ResampleLinear(plane, fromRate, toRate);
    if (planes.empty()) return {};

    const size_t outputFrames = planes.front().size();
    std::vector<float> output;
    output.reserve(outputFrames * static_cast<size_t>(channels));
    for (size_t frame = 0; frame < outputFrames; ++frame) {
        for (int channel = 0; channel < channels; ++channel) {
            output.push_back(planes[static_cast<size_t>(channel)][frame]);
        }
    }
    return output;
}

} // namespace earthvo
