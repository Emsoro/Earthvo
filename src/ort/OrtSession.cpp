// SPDX-License-Identifier: MIT
#include "OrtSession.h"

namespace earthvo {

OrtSession::OrtSession(const std::wstring& modelPath, int intraThreads)
    : env_(ORT_LOGGING_LEVEL_WARNING, "Earthvo"),
      memory_(Ort::MemoryInfo::CreateCpu(OrtArenaAllocator, OrtMemTypeDefault)) {
    options_.SetIntraOpNumThreads(intraThreads);
    options_.SetInterOpNumThreads(1);
    options_.SetGraphOptimizationLevel(ORT_ENABLE_ALL);
    session_ = std::make_unique<Ort::Session>(env_, modelPath.c_str(), options_);
}

std::vector<const char*> OrtSession::InputNames() const {
    Ort::AllocatorWithDefaultOptions allocator;
    inputNameStore_.clear();
    inputNameStore_.reserve(session_->GetInputCount());
    for (size_t i = 0; i < session_->GetInputCount(); ++i) {
        auto name = session_->GetInputNameAllocated(i, allocator);
        inputNameStore_.emplace_back(name.get());
    }
    std::vector<const char*> result;
    result.reserve(inputNameStore_.size());
    for (const auto& name : inputNameStore_) result.push_back(name.c_str());
    return result;
}

std::vector<const char*> OrtSession::OutputNames() const {
    Ort::AllocatorWithDefaultOptions allocator;
    outputNameStore_.clear();
    outputNameStore_.reserve(session_->GetOutputCount());
    for (size_t i = 0; i < session_->GetOutputCount(); ++i) {
        auto name = session_->GetOutputNameAllocated(i, allocator);
        outputNameStore_.emplace_back(name.get());
    }
    std::vector<const char*> result;
    result.reserve(outputNameStore_.size());
    for (const auto& name : outputNameStore_) result.push_back(name.c_str());
    return result;
}

std::vector<int64_t> OrtSession::InputShape(size_t index) const {
    auto typeInfo = session_->GetInputTypeInfo(index);
    auto tensorInfo = typeInfo.GetTensorTypeAndShapeInfo();
    return tensorInfo.GetShape();
}

} // namespace earthvo
