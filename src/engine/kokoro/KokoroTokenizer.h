// SPDX-License-Identifier: MIT
#pragma once

#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

namespace earthvo {

// Reads the `model.vocab` table from Kokoro's tokenizer.json and maps UTF-8
// phoneme strings to token ids. No external JSON library is required.
class KokoroTokenizer final {
public:
    bool Load(const std::wstring& path, std::string* error = nullptr);

    // Adds the leading/trailing $ pad (id 0) and returns at most 512 ids.
    bool Encode(const std::string& ipa, std::vector<int64_t>& ids,
                std::string* error = nullptr) const;

    bool TokenId(const std::string& token, int64_t& id) const;
    size_t VocabularySize() const { return vocabulary_.size(); }

private:
    std::unordered_map<std::string, int64_t> vocabulary_;
};

} // namespace earthvo
