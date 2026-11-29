// SPDX-License-Identifier: MIT
#pragma once

#include "Json.h"
#include "MossTextFrontend.h"
#include "OrtSession.h"

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace earthvo {

struct GlobalState {
    std::vector<float> hidden;                   // [hidden_size] last position
    std::vector<std::vector<float>> past;        // 24 tensors: key0,value0,...
    int64_t validLength = 0;
};

// Prefill + decode_step with 12-layer global KV cache. Used only on the
// inference worker thread.
class MossGlobalDecoder final {
public:
    bool Initialize(const std::wstring& ttsRoot, const std::shared_ptr<Json>& meta,
                    std::string* error = nullptr);

    bool Prefill(const MossRequest& request, GlobalState& out,
                 std::string* error = nullptr);

    // frame: 16 audio token ids; assistant slot is filled by this method.
    bool DecodeStep(const std::vector<int32_t>& frame, const GlobalState& in,
                    GlobalState& out, std::string* error = nullptr);

    int HiddenSize() const { return hiddenSize_; }

private:
    std::unique_ptr<OrtSession> prefill_;
    std::unique_ptr<OrtSession> decode_;
    std::shared_ptr<Json> meta_;
    std::vector<std::string> decodeInputNames_;
    std::vector<std::string> prefillOutputNames_;
    int hiddenSize_ = 768;
    int layers_ = 12;
    int heads_ = 12;
    int headDim_ = 64;
    int nVq_ = 16;
    int assistantSlot_ = 9;
    int audioPad_ = 1024;
};

} // namespace earthvo
