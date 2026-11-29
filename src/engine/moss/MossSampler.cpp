// SPDX-License-Identifier: MIT
#include "MossSampler.h"

#include <algorithm>
#include <limits>
#include <numeric>

namespace earthvo {

int32_t MossSampler::Sample(const float* logits, size_t count,
                            const std::vector<int32_t>& previousTokens,
                            const MossSampleParams& params) {
    if (logits == nullptr || count == 0) return 0;

    std::vector<float> scores(logits, logits + count);
    if (params.repetitionPenalty != 1.0f && !previousTokens.empty()) {
        for (int32_t token : previousTokens) {
            if (token < 0 || static_cast<size_t>(token) >= count) continue;
            float& score = scores[static_cast<size_t>(token)];
            score = score < 0.0f ? score * params.repetitionPenalty
                                 : score / params.repetitionPenalty;
        }
    }

    const float temperature = params.temperature > 0.0f ? params.temperature : 1.0f;
    for (float& score : scores) score /= temperature;

    if (params.topK > 0 && static_cast<size_t>(params.topK) < count) {
        std::vector<float> sorted = scores;
        std::nth_element(sorted.begin(), sorted.begin() + params.topK, sorted.end(), std::greater<float>());
        const float threshold = sorted[static_cast<size_t>(params.topK)];
        for (float& score : scores) {
            if (score < threshold) score = -std::numeric_limits<float>::infinity();
        }
    }

    if (params.topP > 0.0f && params.topP < 1.0f) {
        std::vector<size_t> order(count);
        std::iota(order.begin(), order.end(), 0);
        std::sort(order.begin(), order.end(), [&scores](size_t a, size_t b) {
            return scores[a] > scores[b];
        });
        double maxValue = -std::numeric_limits<double>::infinity();
        for (size_t index : order) {
            if (std::isfinite(scores[index])) {
                maxValue = std::max(maxValue, static_cast<double>(scores[index]));
            }
        }
        double sum = 0.0;
        std::vector<double> probabilities(count, 0.0);
        for (size_t index : order) {
            probabilities[index] = std::exp(static_cast<double>(scores[index]) - maxValue);
            sum += probabilities[index];
        }
        double cumulative = 0.0;
        for (size_t index : order) {
            cumulative += probabilities[index] / sum;
            if (cumulative > params.topP) scores[index] = -std::numeric_limits<float>::infinity();
        }
    }

    double maxValue = -std::numeric_limits<double>::infinity();
    for (float score : scores) {
        if (std::isfinite(score)) maxValue = std::max(maxValue, static_cast<double>(score));
    }
    std::vector<double> weights(count, 0.0);
    double total = 0.0;
    for (size_t i = 0; i < count; ++i) {
        weights[i] = std::exp(static_cast<double>(scores[i]) - maxValue);
        total += weights[i];
    }

    double randomValue = distribution_(rng_);
    for (size_t i = 0; i < count; ++i) {
        randomValue -= weights[i] / total;
        if (randomValue <= 0.0) return static_cast<int32_t>(i);
    }
    return static_cast<int32_t>(count - 1);
}

} // namespace earthvo
