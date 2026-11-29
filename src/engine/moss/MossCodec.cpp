// SPDX-License-Identifier: MIT
#include "MossCodec.h"

#include "ModelPaths.h"
#include "Utf8.h"

#include <algorithm>

namespace earthvo {
namespace {

bool Fail(std::string* error, const char* message) {
    if (error) *error = message;
    return false;
}

std::vector<std::string> ReadNames(const std::shared_ptr<Json>& onnx, const char* key,
                                   std::vector<std::string> fallback) {
    if (!onnx) return fallback;
    const auto node = onnx->Get(key);
    if (!node || !node->IsArray() || node->AsArray().empty()) return fallback;
    std::vector<std::string> names;
    for (const auto& item : node->AsArray()) names.push_back(item->AsString());
    return names;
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
        if (config->Get("num_quantizers"))
            numQuantizers_ = config->Get("num_quantizers")->AsInt();
    }
    const auto onnx = meta->Get("onnx");
    encodeInputNames_ = ReadNames(onnx, "encode_input_names", encodeInputNames_);
    encodeOutputNames_ = ReadNames(onnx, "encode_output_names", encodeOutputNames_);

    const auto files = meta->Get("files");
    if (!files) return Fail(error, "codec meta 缺少 files 配置");
    const auto encodeName = files->Get("encode");
    const auto decodeName = files->Get("decode_full");
    if (!encodeName || !decodeName) return Fail(error, "codec meta 缺少模型文件名");

    const std::wstring encodePath = JoinPath(codecRoot, Utf8ToWide(encodeName->AsString()));
    const std::wstring decodePath = JoinPath(codecRoot, Utf8ToWide(decodeName->AsString()));
    if (!FileExists(encodePath)) return Fail(error, "找不到 codec encode 模型");
    if (!FileExists(decodePath)) return Fail(error, "找不到 codec decode_full 模型");
    try {
        encode_ = std::make_unique<OrtSession>(encodePath, 2);
        decode_ = std::make_unique<OrtSession>(decodePath, 2);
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

bool MossCodec::Encode(const std::vector<float>& pcm, int sampleRate, int channels,
                       std::vector<std::vector<int32_t>>& frames, std::string* error) {
    if (!encode_) return Fail(error, "MOSS codec encode 未初始化");
    if (sampleRate != sampleRate_ || channels != channels_)
        return Fail(error, "参考音频必须为 48 kHz stereo");
    if (pcm.empty() || channels <= 0) return Fail(error, "参考音频 PCM 为空");

    const int64_t frameCount = static_cast<int64_t>(pcm.size() / static_cast<size_t>(channels));
    if (frameCount <= 0) return Fail(error, "参考音频采样帧不足");

    std::vector<float> waveform;
    waveform.reserve(pcm.size());
    for (int channel = 0; channel < channels; ++channel) {
        for (int64_t frame = 0; frame < frameCount; ++frame) {
            waveform.push_back(pcm[static_cast<size_t>(frame) * static_cast<size_t>(channels) +
                                   static_cast<size_t>(channel)]);
        }
    }
    const int64_t waveformShape[3] = {1, channels, frameCount};
    std::vector<int32_t> lengths = {static_cast<int32_t>(frameCount)};
    const int64_t lengthsShape[1] = {1};

    const auto inputNative = encode_->InputNames();
    std::vector<Ort::Value> inputs;
    inputs.reserve(inputNative.size());
    for (const char* name : inputNative) {
        const std::string key(name);
        if (encodeInputNames_.size() >= 2 && key == encodeInputNames_[0]) {
            inputs.emplace_back(Ort::Value::CreateTensor<float>(
                encode_->Memory(), waveform.data(), waveform.size(), waveformShape, 3));
        } else if (encodeInputNames_.size() >= 2 && key == encodeInputNames_[1]) {
            inputs.emplace_back(Ort::Value::CreateTensor<int32_t>(
                encode_->Memory(), lengths.data(), lengths.size(), lengthsShape, 1));
        } else {
            inputs.emplace_back(nullptr);
        }
    }

    std::vector<const char*> outputNames;
    outputNames.reserve(encodeOutputNames_.size());
    for (const auto& name : encodeOutputNames_) outputNames.push_back(name.c_str());

    Ort::RunOptions options;
    std::vector<Ort::Value> outputs;
    try {
        outputs = encode_->Session().Run(options, inputNative.data(), inputs.data(),
                                         inputs.size(), outputNames.data(), outputNames.size());
    } catch (const std::exception& e) {
        if (error) *error = std::string("codec 编码失败：") + e.what();
        return false;
    }
    if (outputs.size() < 2) return Fail(error, "codec encode 输出不足");

    const auto shape = outputs[0].GetTensorTypeAndShapeInfo().GetShape();
    if (shape.size() != 3) return Fail(error, "codec audio_codes 形状错误");
    const int nVq = static_cast<int>(shape[2]);
    const int64_t available = shape[1];
    const int64_t reported = *outputs[1].GetTensorData<int32_t>();
    const int64_t codeLength = std::min(reported, available);
    if (nVq <= 0 || codeLength <= 0) return Fail(error, "codec 编码帧无效");

    const int32_t* codes = outputs[0].GetTensorData<int32_t>();
    frames.clear();
    frames.reserve(static_cast<size_t>(codeLength));
    for (int64_t frame = 0; frame < codeLength; ++frame) {
        std::vector<int32_t> row;
        row.reserve(static_cast<size_t>(nVq));
        for (int channel = 0; channel < nVq; ++channel) {
            row.push_back(codes[frame * static_cast<int64_t>(nVq) + channel]);
        }
        frames.push_back(std::move(row));
    }
    numQuantizers_ = nVq;
    return true;
}

} // namespace earthvo
