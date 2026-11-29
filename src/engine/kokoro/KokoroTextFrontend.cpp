// SPDX-License-Identifier: MIT
#include "KokoroTextFrontend.h"

#include "Utf8.h"
#include "ZhG2P.h"

namespace earthvo {

bool KokoroTextFrontend::Initialize(const KokoroTokenizer& tokenizer,
                                    const std::string& espeakDataPath,
                                    std::string* error) {
    tokenizer_ = &tokenizer;
    return g2p_.Initialize(espeakDataPath, error);
}

bool KokoroTextFrontend::Tokenize(const std::wstring& text, std::vector<int64_t>& ids,
                                  std::string* error) {
    if (tokenizer_ == nullptr || !g2p_.Ready()) {
        if (error) *error = "文本前端未初始化";
        return false;
    }

    ids.clear();
    ids.push_back(0); // leading $
    size_t tokenCount = 0;
    for (const auto& clause : SplitClauses(text)) {
        const std::string ipa = g2p_.Phonemize(clause.text, error);
        if (ipa.empty()) continue;

        std::vector<int64_t> clauseIds;
        if (!tokenizer_->Encode(ipa, clauseIds, error)) return false;
        // Encode adds $ on both sides; strip them before joining clauses.
        if (clauseIds.size() >= 2) {
            for (size_t i = 1; i + 1 < clauseIds.size(); ++i) {
                ids.push_back(clauseIds[i]);
                ++tokenCount;
            }
        }
        if (!clause.punctuation.empty()) {
            int64_t punctuation = 0;
            if (tokenizer_->TokenId(clause.punctuation, punctuation)) {
                ids.push_back(punctuation);
                ++tokenCount;
            }
        }
        if (tokenCount > 510) {
            ids.clear();
            if (error) *error = "文本过长：音素 token 超过 510";
            return false;
        }
    }

    if (ids.size() <= 1) {
        ids.clear();
        if (error) *error = "未能从文本生成任何音素";
        return false;
    }
    ids.push_back(0); // trailing $
    return true;
}

bool KokoroTextFrontend::Tokenize(const std::wstring& text, const std::string& voice,
                                  std::vector<int64_t>& ids, std::string* error) {
    const bool chineseVoice = voice.rfind("zf_", 0) == 0 || voice.rfind("zm_", 0) == 0;
    if (!chineseVoice) return Tokenize(text, ids, error);
    if (tokenizer_ == nullptr || !g2p_.Ready()) {
        if (error) *error = "文本前端未初始化";
        return false;
    }

    std::string g2pError;
    const std::wstring ipaWide = ZhG2P::Instance().Phonemize(text, &g2p_, &g2pError);
    if (ipaWide.empty()) {
        if (error) *error = g2pError.empty() ? "未能从中文文本生成任何音素" : g2pError;
        return false;
    }

    std::vector<int64_t> encoded;
    if (!tokenizer_->Encode(WideToUtf8(ipaWide), encoded, error)) return false;
    ids.clear();
    ids.push_back(0); // leading $
    for (size_t i = 1; i + 1 < encoded.size(); ++i) ids.push_back(encoded[i]);
    if (ids.size() <= 1 || ids.size() > 511) {
        ids.clear();
        if (error) *error = "中文文本音素数量异常";
        return false;
    }
    ids.push_back(0); // trailing $
    return true;
}

} // namespace earthvo
