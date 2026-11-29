// SPDX-License-Identifier: MIT
#pragma once

#include "Json.h"
#include "MossSampler.h"
#include "OrtSession.h"

#include <cstdint>
#include <memory>
#include <set>
#include <string>
#include <vector>

namespace earthvo {

// Generates one 16-channel RVQ frame from the global hidden state.
// `fixed` mode delegates sampling to local_fixed_sampled_frame.onnx;
// `full` mode uses local_cached_step + a C++ sampler.
class MossLocalDecoder final {
public:
    bool Initialize(const std::wstring& ttsRoot, const std::shared_ptr<Json>& meta,
                    const std::shared_ptr<Json>& manifest, std::string* error = nullptr);

    bool GenerateFrameFixed(const std::vector<float>& hidden, std::vector<int32_t>& frame,
                            bool& shouldContinue, std::string* error = nullptr);

    bool GenerateFrameFull(const std::vector<float>& hidden, std::vector<int32_t>& frame,
                           bool& shouldContinue, std::string* error = nullptr);

    void Reset();

private:
    std::shared_ptr<Json> meta_;
    std::shared_ptr<Json> manifest_;
    std::unique_ptr<OrtSession> fixed_;
    std::unique_ptr<OrtSession> cached_;
    MossSampler sampler_;
    std::vector<std::set<int32_t>> previousSets_;
    std::vector<std::vector<float>> localPast_;
    int64_t localPastLength_ = 0;
    int nVq_ = 16;
    int codebookSize_ = 1024;
    int assistantSlot_ = 9;
    int audioEnd_ = 7;
};

} // namespace earthvo
