// SPDX-License-Identifier: MIT
#pragma once

#include "Json.h"
#include "MossTokenizer.h"

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace earthvo {

struct MossRequest {
    std::vector<std::vector<int32_t>> inputIds;
    std::vector<std::vector<int32_t>> attentionMask;
    std::vector<int32_t> textTokenIds;
};

class MossTextFrontend final {
public:
    bool Initialize(const MossTokenizer& tokenizer,
                    const std::shared_ptr<Json>& manifest,
                    const std::shared_ptr<Json>& ttsMeta,
                    std::string* error = nullptr);

    bool BuildRequest(const std::wstring& text,
                      const std::vector<std::vector<int32_t>>& promptAudioCodes,
                      MossRequest& out, std::string* error = nullptr) const;

private:
    const MossTokenizer* tokenizer_ = nullptr;
    std::shared_ptr<Json> manifest_;
    std::shared_ptr<Json> ttsMeta_;
};

} // namespace earthvo
