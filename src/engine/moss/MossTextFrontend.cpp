// SPDX-License-Identifier: MIT
#include "MossTextFrontend.h"

#include "TextNormalizer.h"

#include <algorithm>

namespace earthvo {
namespace {

std::wstring Normalize(const std::wstring& input) {
    std::wstring text;
    text.reserve(input.size() + 16);
    for (wchar_t raw : input) {
        wchar_t ch = raw;
        if (ch >= 0xFF01 && ch <= 0xFF5E) ch = static_cast<wchar_t>(ch - 0xFEE0);
        if (ch == L'\r' || ch == L'\n' || ch == L'\t') ch = L' ';
        if (ch == L' ' && !text.empty() && text.back() == L' ') continue;
        text.push_back(ch);
    }
    while (!text.empty() && text.front() == L' ') text.erase(text.begin());
    while (!text.empty() && text.back() == L' ') text.pop_back();
    if (text.empty()) return text;

    if (ContainsChinese(text)) {
        const wchar_t last = text.back();
        if (!(last == L'.' || last == L'!' || last == L'?' || last == L'\u3002' ||
              last == L'\uFF01' || last == L'\uFF1F' || last == L';' || last == L'\uFF1B')) {
            text.push_back(L'\u3002');
        }
    } else {
        if (text.front() >= L'a' && text.front() <= L'z') text.front() -= L'a' - L'A';
        const wchar_t last = text.back();
        if ((last >= L'0' && last <= L'9') || (last >= L'a' && last <= L'z') ||
            (last >= L'A' && last <= L'Z')) {
            text.push_back(L'.');
        }
    }
    return text;
}

std::vector<std::wstring> SplitByPunctuation(const std::wstring& text,
                                             const std::wstring& punctuation) {
    std::vector<std::wstring> parts;
    std::wstring current;
    for (wchar_t ch : text) {
        current.push_back(ch);
        if (punctuation.find(ch) != std::wstring::npos) {
            if (!current.empty()) parts.push_back(current);
            current.clear();
        }
    }
    if (!current.empty()) parts.push_back(current);
    return parts;
}

bool Fail(std::string* error, const char* message) {
    if (error) *error = message;
    return false;
}

} // namespace

bool MossTextFrontend::Initialize(const MossTokenizer& tokenizer,
                                  const std::shared_ptr<Json>& manifest,
                                  const std::shared_ptr<Json>& ttsMeta,
                                  std::string* error) {
    tokenizer_ = &tokenizer;
    manifest_ = manifest;
    ttsMeta_ = ttsMeta;
    if (!manifest_ || !ttsMeta_) return Fail(error, "MOSS manifest/meta 未加载");
    return true;
}

bool MossTextFrontend::BuildRequest(const std::wstring& rawText,
                                    const std::vector<std::vector<int32_t>>& promptAudioCodes,
                                    MossRequest& out, std::string* error) const {
    if (tokenizer_ == nullptr) return Fail(error, "MOSS 文本前端未初始化");

    const std::wstring text = Normalize(rawText);
    if (text.empty()) return Fail(error, "输入文本为空");

    // Chunk by sentence/clause with a 75-token budget, as in the reference runtime.
    constexpr size_t maxTokens = 75;
    std::vector<std::wstring> chunks;
    for (const auto& sentence : SplitByPunctuation(text, L".!?。！？；;")) {
        std::vector<int32_t> ids;
        tokenizer_->Encode(sentence, ids);
        if (ids.size() <= maxTokens) {
            chunks.push_back(sentence);
            continue;
        }
        for (const auto& clause : SplitByPunctuation(sentence, L",，、：:")) {
            tokenizer_->Encode(clause, ids);
            if (ids.size() <= maxTokens) {
                chunks.push_back(clause);
                continue;
            }
            std::wstring remaining = clause;
            while (!remaining.empty()) {
                size_t low = 1;
                size_t high = remaining.size();
                size_t best = 1;
                while (low <= high) {
                    const size_t middle = (low + high) / 2;
                    tokenizer_->Encode(remaining.substr(0, middle), ids);
                    if (ids.size() <= maxTokens) {
                        best = middle;
                        low = middle + 1;
                    } else {
                        high = middle - 1;
                    }
                }
                chunks.push_back(remaining.substr(0, best));
                remaining = remaining.substr(best);
            }
        }
    }

    std::vector<int32_t> textTokenIds;
    for (const auto& chunk : chunks) {
        std::vector<int32_t> chunkIds;
        if (!tokenizer_->Encode(chunk, chunkIds, error)) return false;
        textTokenIds.insert(textTokenIds.end(), chunkIds.begin(), chunkIds.end());
    }
    if (textTokenIds.empty()) return Fail(error, "未能生成文本 token");

    const auto config = ttsMeta_->Get("model_config");
    const auto templates = manifest_->Get("prompt_templates");
    if (!config || !templates) return Fail(error, "manifest 缺少 prompt 模板");

    const int32_t audioPad = config->Get("audio_pad_token_id")->AsInt();
    const int32_t audioStart = config->Get("audio_start_token_id")->AsInt();
    const int32_t audioEnd = config->Get("audio_end_token_id")->AsInt();
    const int32_t userSlot = config->Get("audio_user_slot_token_id")->AsInt();
    const int32_t nVq = config->Get("n_vq")->AsInt();
    if (nVq <= 0) return Fail(error, "n_vq 无效");

    auto prefix = templates->Get("user_prompt_prefix_token_ids")->AsIntArray();
    auto after = templates->Get("user_prompt_after_reference_token_ids")->AsIntArray();
    auto assistant = templates->Get("assistant_prompt_prefix_token_ids")->AsIntArray();
    prefix.push_back(audioStart);

    std::vector<int32_t> suffix;
    suffix.push_back(audioEnd);
    suffix.insert(suffix.end(), after.begin(), after.end());
    suffix.insert(suffix.end(), textTokenIds.begin(), textTokenIds.end());
    suffix.insert(suffix.end(), assistant.begin(), assistant.end());
    suffix.push_back(audioStart);

    auto appendTextRows = [&](const std::vector<int32_t>& tokens) {
        for (int32_t token : tokens) {
            std::vector<int32_t> row(static_cast<size_t>(nVq) + 1, audioPad);
            row[0] = token;
            out.inputIds.push_back(std::move(row));
        }
    };
    appendTextRows(prefix);
    for (const auto& codes : promptAudioCodes) {
        std::vector<int32_t> row(static_cast<size_t>(nVq) + 1, audioPad);
        row[0] = userSlot;
        for (int32_t i = 0; i < nVq && i < static_cast<int32_t>(codes.size()); ++i)
            row[static_cast<size_t>(i) + 1] = codes[static_cast<size_t>(i)];
        out.inputIds.push_back(std::move(row));
    }
    appendTextRows(suffix);

    out.attentionMask.assign(1, std::vector<int32_t>(out.inputIds.size(), 1));
    out.textTokenIds = textTokenIds;
    return true;
}

} // namespace earthvo
