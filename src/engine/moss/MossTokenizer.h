// SPDX-License-Identifier: MIT
#pragma once

#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

namespace earthvo {

// BPE tokenizer backed by a table exported from tokenizer.model with
// tools/export_spm_vocab.py. Scores in the table are negative merge ranks, so
// the highest score wins during merging.
class MossTokenizer final {
public:
    bool Load(const std::wstring& path, std::string* error = nullptr);

    bool Encode(const std::wstring& text, std::vector<int32_t>& ids,
                std::string* error = nullptr) const;

    size_t PieceCount() const { return idByPiece_.size(); }

private:
    std::unordered_map<std::string, int32_t> idByPiece_;
    std::unordered_map<std::string, float> scoreByPiece_;
};

} // namespace earthvo
