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

} // namespace earthvo
