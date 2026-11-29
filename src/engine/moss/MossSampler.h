// SPDX-License-Identifier: MIT
#pragma once

#include <cmath>
#include <cstdint>
#include <random>
#include <vector>

namespace earthvo {

struct MossSampleParams {
    float temperature = 1.0f;
    float topP = 1.0f;
    int topK = 50;
    float repetitionPenalty = 1.0f;
};

class MossSampler final {
public:
    explicit MossSampler(uint32_t seed = 1234) : rng_(seed), distribution_(0.0f, 0.99999994f) {}

    int32_t Sample(const float* logits, size_t count,
                   const std::vector<int32_t>& previousTokens,
                   const MossSampleParams& params);

    float Uniform() { return distribution_(rng_); }

private:
    std::mt19937 rng_;
    std::uniform_real_distribution<float> distribution_;
};

} // namespace earthvo
