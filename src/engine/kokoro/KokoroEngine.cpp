// SPDX-License-Identifier: MIT
#include "KokoroEngine.h"

#include "ModelPaths.h"
#include "Utf8.h"

#include <algorithm>
#include <chrono>
#include <vector>

namespace earthvo {
namespace {

int NameIndex(const std::vector<const char*>& names, const char* wanted) {
    for (size_t i = 0; i < names.size(); ++i) {
        if (std::string(names[i]) == wanted) return static_cast<int>(i);
    }
    return -1;
}

} // namespace

KokoroEngine::KokoroEngine(ModelPaths paths)
    : paths_(std::move(paths)), voices_(paths_.kokoroVoices) {}

bool KokoroEngine::Initialize(std::string* error) {
    if (initialized_) return true;

    if (!FileExists(paths_.kokoroModel) || !FileExists(paths_.kokoroTokenizer)) {
        if (error) *error = "找不到 Kokoro 模型文件：" + WideToUtf8(paths_.kokoroRoot);
        return false;
    }
    if (!tokenizer_.Load(paths_.kokoroTokenizer, error)) return false;
    if (!frontend_.Initialize(tokenizer_, WideToUtf8(paths_.espeakData), error)) return false;

    try {
        session_ = std::make_unique<OrtSession>(paths_.kokoroModel, 2);
    } catch (const std::exception& e) {
        if (error) *error = std::string("ONNX Runtime 初始化失败：") + e.what();
        return false;
    }

    initialized_ = true;
    return true;
}

TtsResult KokoroEngine::Synthesize(const std::wstring& text, const std::string& voice,
                                   float speed, const ProgressCallback& progress,
                                   const CancelFlag& cancel, std::string* error) {
    TtsResult result;
    if (!initialized_ && !Initialize(error)) return result;

    const auto started = std::chrono::steady_clock::now();
    std::vector<int64_t> ids;
    if (!frontend_.Tokenize(text, voice, ids, error)) return result;
    if (progress) progress(8);

    // The .bin style table is indexed by the phoneme count. `ids` includes the
    // leading/trailing $ pad ids, so using ids.size() here picked the style two
    // entries too far and produced the wrong (often rushed-sounding) voice.
    const size_t phonemeCount = ids.size() >= 2 ? ids.size() - 2 : ids.size();
    const float* style = voices_.GetStyle(voice, phonemeCount, error);
    if (style == nullptr) return result;

    const size_t tokenCount = ids.size();
    std::vector<float> styleCopy(style, style + 256);
    if (cancel && cancel->load()) return result;

    const auto inputNames = session_->InputNames();
    const auto outputNames = session_->OutputNames();
    const int idsIndex = NameIndex(inputNames, "input_ids");
    const int styleIndex = NameIndex(inputNames, "style");
    const int speedIndex = NameIndex(inputNames, "speed");
    if (idsIndex < 0 || styleIndex < 0 || speedIndex < 0 || outputNames.empty()) {
        if (error) *error = "Kokoro ONNX 输入输出名称不匹配";
        return result;
    }

    const int64_t idsShape[2] = {1, static_cast<int64_t>(tokenCount)};
    const int64_t styleShape[2] = {1, 256};
    const int64_t speedShape[1] = {1};
    float speedValue = std::clamp(speed, 0.5f, 2.0f);
    // The zf_/zm_ voice packs are trained for the Mandarin G2P tempo.
    // Our C++ frontend uses espeak IPA; at speed=1.0 those styles arrive
    // noticeably rushed. Compensate only for those packs, leaving English
    // voices at the official default.
    const bool legacyZhStyle = voice.rfind("zf_", 0) == 0 || voice.rfind("zm_", 0) == 0;
    const auto paths = ResolveModelPaths();
    const bool isV11Zh = paths.kokoroRoot.find(L"v1.1") != std::wstring::npos;
    if (legacyZhStyle && !isV11Zh) {
        speedValue = std::clamp(speedValue * 0.8f, 0.5f, 2.0f);
    }

    auto makeIds = [&] {
        return Ort::Value::CreateTensor<int64_t>(
            session_->Memory(), ids.data(), ids.size(), idsShape, 2);
    };
    auto makeStyle = [&] {
        return Ort::Value::CreateTensor<float>(
            session_->Memory(), styleCopy.data(), styleCopy.size(), styleShape, 2);
    };
    auto makeSpeed = [&] {
        return Ort::Value::CreateTensor<float>(
            session_->Memory(), &speedValue, 1, speedShape, 1);
    };

    std::vector<Ort::Value> inputs;
    inputs.reserve(inputNames.size());
    for (size_t i = 0; i < inputNames.size(); ++i) {
        const std::string name = inputNames[i];
        if (name == "input_ids") inputs.emplace_back(makeIds());
        else if (name == "style") inputs.emplace_back(makeStyle());
        else if (name == "speed") inputs.emplace_back(makeSpeed());
        else inputs.emplace_back(nullptr);
    }

    if (progress) progress(35);
    try {
        Ort::RunOptions runOptions;
        auto outputs = session_->Session().Run(runOptions,
                                               inputNames.data(), inputs.data(), inputs.size(),
                                               outputNames.data(), outputNames.size());
        if (outputs.empty()) {
            if (error) *error = "ONNX Runtime 没有输出";
            return result;
        }
        const auto tensorInfo = outputs[0].GetTensorTypeAndShapeInfo();
        const size_t sampleCount = tensorInfo.GetElementCount();
        const float* samples = outputs[0].GetTensorData<float>();
        result.audio.pcm.assign(samples, samples + sampleCount);
        result.audio.sampleRate = SampleRate();
        result.audio.channels = Channels();
    } catch (const std::exception& e) {
        if (error) *error = std::string("推理失败：") + e.what();
        return result;
    }

    if (cancel && cancel->load()) return result;
    if (progress) progress(100);

    const auto elapsed = std::chrono::duration<double>(
        std::chrono::steady_clock::now() - started).count();
    const double audioSeconds = static_cast<double>(result.audio.pcm.size()) /
                                static_cast<double>(SampleRate() * Channels());
    result.rtf = elapsed > 0.0 ? elapsed / std::max(audioSeconds, 0.001) : 0.0;
    result.ok = !result.audio.pcm.empty();
    if (!result.ok && error) *error = "生成的音频为空";
    return result;
}

} // namespace earthvo
