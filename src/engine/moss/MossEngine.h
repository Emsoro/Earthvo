// SPDX-License-Identifier: MIT
#pragma once

#include "ITtsEngine.h"
#include "Json.h"
#include "MossCodec.h"
#include "MossGlobalDecoder.h"
#include "MossLocalDecoder.h"
#include "MossTextFrontend.h"
#include "MossTokenizer.h"
#include "ModelPaths.h"

#include <memory>

namespace earthvo {

class VoiceprintStore;

class MossEngine final : public ITtsEngine {
public:
    explicit MossEngine(ModelPaths paths = ResolveModelPaths());

    bool Initialize(std::string* error) override;
    TtsResult Synthesize(const std::wstring& text, const std::string& voice, float speed,
                         const ProgressCallback& progress, const CancelFlag& cancel,
                         std::string* error) override;
    bool AnalyzeVoiceprint(const std::wstring& wavPath, const std::string& name,
                           bool consent, VoiceprintProfile& out,
                           const ProgressCallback& progress, const CancelFlag& cancel,
                           std::string* error) override;

    void SetVoiceprintStore(std::shared_ptr<VoiceprintStore> store) {
        voiceprintStore_ = std::move(store);
    }

    int SampleRate() const override { return codec_.SampleRate(); }
    int Channels() const override { return codec_.Channels(); }

private:
    std::vector<std::vector<int32_t>> ResolvePromptCodes(const std::string& voice) const;

    ModelPaths paths_;
    std::shared_ptr<Json> manifest_;
    std::shared_ptr<Json> ttsMeta_;
    std::shared_ptr<Json> codecMeta_;
    MossTokenizer tokenizer_;
    MossTextFrontend frontend_;
    MossGlobalDecoder global_;
    MossLocalDecoder local_;
    MossCodec codec_;
    std::shared_ptr<VoiceprintStore> voiceprintStore_;
    bool initialized_ = false;
};

} // namespace earthvo
