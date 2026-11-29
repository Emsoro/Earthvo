// SPDX-License-Identifier: MIT
#pragma once

#include "onnxruntime_cxx_api.h"

#include <memory>
#include <string>
#include <vector>

namespace earthvo {

// Thin owner of one ORT session. Sessions are created and used exclusively on
// the inference worker thread; never share a session between threads.
class OrtSession final {
public:
    explicit OrtSession(const std::wstring& modelPath, int intraThreads = 2);

    Ort::Session& Session() { return *session_; }
    Ort::MemoryInfo& Memory() { return memory_; }

    std::vector<const char*> InputNames() const;
    std::vector<const char*> OutputNames() const;

    // Shape of an input, e.g. {"input_ids", {1, 128}}.
    std::vector<int64_t> InputShape(size_t index) const;

private:
    Ort::Env env_;
    Ort::SessionOptions options_;
    std::unique_ptr<Ort::Session> session_;
    Ort::MemoryInfo memory_;
    mutable std::vector<std::string> inputNameStore_;
    mutable std::vector<std::string> outputNameStore_;
};

} // namespace earthvo
