// SPDX-License-Identifier: MIT
#pragma once

#include "ITtsEngine.h"
#include "KokoroTextFrontend.h"
#include "KokoroTokenizer.h"
#include "KokoroVoiceBank.h"
#include "ModelPaths.h"
#include "OrtSession.h"

#include <memory>

namespace earthvo {

class KokoroEngine final : public ITtsEngine {
public:
    explicit KokoroEngine(ModelPaths paths = ResolveModelPaths());

    bool Initialize(std::string* error) override;
    TtsResult Synthesize(const std::wstring& text, const std::string& voice, float speed,
                         const ProgressCallback& progress, const CancelFlag& cancel,
                         std::string* error) override;

    int SampleRate() const override { return 24000; }
    int Channels() const override { return 1; }

private:
    ModelPaths paths_;
    KokoroTokenizer tokenizer_;
    KokoroTextFrontend frontend_;
    KokoroVoiceBank voices_;
    std::unique_ptr<OrtSession> session_;
    bool initialized_ = false;
};

} // namespace earthvo
