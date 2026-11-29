// SPDX-License-Identifier: MIT
#pragma once

#include "KokoroTokenizer.h"
#include "TextNormalizer.h"
#include "EspeakG2P.h"

#include <cstdint>
#include <string>
#include <vector>

namespace earthvo {

class KokoroTextFrontend final {
public:
    bool Initialize(const KokoroTokenizer& tokenizer, const std::string& espeakDataPath,
                    std::string* error = nullptr);

    bool Tokenize(const std::wstring& text, std::vector<int64_t>& ids,
                  std::string* error = nullptr);
    bool Tokenize(const std::wstring& text, const std::string& voice,
                  std::vector<int64_t>& ids, std::string* error = nullptr);

private:
    const KokoroTokenizer* tokenizer_ = nullptr;
    EspeakG2P g2p_;
};

} // namespace earthvo
