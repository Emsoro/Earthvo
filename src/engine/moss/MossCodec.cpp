// SPDX-License-Identifier: MIT
#include "MossCodec.h"

#include "ModelPaths.h"
#include "Utf8.h"

namespace earthvo {
namespace {

bool Fail(std::string* error, const char* message) {
    if (error) *error = message;
    return false;
}

} // namespace

bool MossCodec::Initialize(const std::wstring& codecRoot,
                           const std::shared_ptr<Json>& meta,
                           std::string* error) {
    if (!meta) return Fail(error, "codec meta 未加载");
    const auto config = meta->Get("codec_config");
    if (config) {
        sampleRate_ = config->Get("sample_rate")->AsInt();
        channels_ = config->Get("channels")->AsInt();
    }
    const auto files = meta->Get("files");
    const std::wstring path = JoinPath(
        codecRoot, Utf8ToWide(files->Get("decode_full")->AsString()));
    if (!FileExists(path)) return Fail(error, "找不到 codec decode_full 模型");
    try {
        decode_ = std::make_unique<OrtSession>(path, 2);
    } catch (const std::exception& e) {
        if (error) *error = std::string("codec ORT 初始化失败：") + e.what();
        return false;
    }
    return true;
}

bool MossCodec::DecodeFull(const std::vector<std::vector<int32_t>>& frames,
                           std::vector<float>& pcm, std::string* error) {
    if (!decode_) return Fail(error, "MOSS codec 未初始化");
    if (frames.empty()) return Fail(error, "没有可解码的音频帧");

    const int nVq = static_cast<int>(frames.front().size());
    std::vector<int32_t> codes;
    codes.reserve(frames.size() * static_cast<size_t>(nVq));
    for (const auto& frame : frames) {
        for (int i = 0; i < nVq; ++i) {
            codes.push_back(i < static_cast<int>(frame.size()) ? frame[static_cast<size_t>(i)] : 0);
        }
    }
    const int64_t codesShape[3] = {1, static_cast<int64_t>(frames.size()), nVq};
    std::vector<int32_t> lengths = {static_cast<int32_t>(frames.size())};
    const int64_t lengthsShape[1] = {1};

    const auto inputNative = decode_->InputNames();
    std::vector<Ort::Value> inputs;
    inputs.reserve(inputNative.size());
    for (const char* name : inputNative) {
        const std::string key(name);
        if (key == "audio_codes") {
            inputs.emplace_back(Ort::Value::CreateTensor<int32_t>(
                decode_->Memory(), codes.data(), codes.size(), codesShape, 3));
        } else if (key == "audio_code_lengths") {
            inputs.emplace_back(Ort::Value::CreateTensor<int32_t>(
                decode_->Memory(), lengths.data(), lengths.size(), lengthsShape, 1));
        } else {
            inputs.emplace_back(nullptr);
        }
    }

    const char* outputNames[] = {"audio", "audio_lengths"};
    Ort::RunOptions options;
    std::vector<Ort::Value> outputs;
    try {
        outputs = decode_->Session().Run(options, inputNative.data(), inputs.data(),
                                         inputs.size(), outputNames, 2);
    } catch (const std::exception& e) {
        if (error) *error = std::string("codec 解码失败：") + e.what();
        return false;
    }
    if (outputs.size() < 2) return Fail(error, "codec 输出不足");

    const int32_t sampleCount = *outputs[1].GetTensorData<int32_t>();
    const float* audio = outputs[0].GetTensorData<float>();
    const auto shape = outputs[0].GetTensorTypeAndShapeInfo().GetShape();
    if (shape.size() != 3) return Fail(error, "codec audio 形状错误");
    const int outputChannels = static_cast<int>(shape[1]);
    if (sampleCount <= 0 || outputChannels <= 0) return Fail(error, "codec 输出长度无效");

    pcm.clear();
    pcm.reserve(static_cast<size_t>(sampleCount) * static_cast<size_t>(outputChannels));
    for (int sample = 0; sample < sampleCount; ++sample) {
        for (int channel = 0; channel < outputChannels; ++channel) {
            pcm.push_back(audio[static_cast<size_t>(channel) * static_cast<size_t>(sampleCount) +
                                static_cast<size_t>(sample)]);
        }
    }
    channels_ = outputChannels;
    return !pcm.empty();
}

} // namespace earthvo
