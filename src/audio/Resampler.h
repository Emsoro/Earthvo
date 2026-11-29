// SPDX-License-Identifier: MIT
#pragma once

#include <vector>

namespace earthvo {

// Linear interpolation resampler. Adequate for playback/export at 48 kHz when
// the synthesizer produces 24 kHz; no claims about audiophile quality.
std::vector<float> ResampleLinear(const std::vector<float>& input, int fromRate,
                                  int toRate);

} // namespace earthvo
