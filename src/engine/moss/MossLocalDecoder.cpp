// SPDX-License-Identifier: MIT
#include "MossLocalDecoder.h"

#include "ModelPaths.h"
#include "Utf8.h"

#include <algorithm>

namespace earthvo {
namespace {

bool Fail(std::string* error, const char* message) {
    if (error) *error = message;
    return false;
}

} // namespace

bool MossLocalDecoder::Initialize(const std::wstring& ttsRoot,
                                  const std::shared_ptr<Json>& meta,
                                  const std::shared_ptr<Json>& manifest,
                                  std::string* error) {
    meta_ = meta;
    manifest_ = manifest;
    if (!meta_ || !manifest_) return Fail(error, "MOSS meta/manifest 未加载");

    const auto config = meta_->Get("model_config");
    nVq_ = config->Get("n_vq")->AsInt();
    codebookSize_ = config->Get("audio_codebook_sizes")->AsIntArray()[0];
    assistantSlot_ = config->Get("audio_assistant_slot_token_id")->AsInt();
    audioEnd_ = config->Get("audio_end_token_id")->AsInt();

    const auto files = meta_->Get("files");
    const std::wstring fixedPath = JoinPath(
        ttsRoot, Utf8ToWide(files->Get("local_fixed_sampled_frame")->AsString()));
    const std::wstring cachedPath = JoinPath(
        ttsRoot, Utf8ToWide(files->Get("local_cached_step")->AsString()));
    if (!FileExists(fixedPath) || !FileExists(cachedPath))
        return Fail(error, "找不到 MOSS local decoder 模型");

    try {
        fixed_ = std::make_unique<OrtSession>(fixedPath, 2);
        cached_ = std::make_unique<OrtSession>(cachedPath, 2);
    } catch (const std::exception& e) {
        if (error) *error = std::string("MOSS local ORT 初始化失败：") + e.what();
        return false;
    }

    previousSets_.assign(static_cast<size_t>(nVq_), {});
    const auto localConfig = meta_->Get("model_config");
    const int localLayers = localConfig->Get("local_layers")->AsInt();
    const int localHeads = localConfig->Get("local_heads")->AsInt();
    const int localDim = localConfig->Get("local_head_dim")->AsInt();
    localPast_.assign(static_cast<size_t>(localLayers * 2), std::vector<float>());
    (void)localHeads;
    (void)localDim;
    localPastLength_ = 0;
    return true;
}

void MossLocalDecoder::Reset() {
    previousSets_.assign(static_cast<size_t>(nVq_), {});
    for (auto& cache : localPast_) cache.clear();
    localPastLength_ = 0;
}

bool MossLocalDecoder::GenerateFrameFixed(const std::vector<float>& hidden,
                                          std::vector<int32_t>& frame,
                                          bool& shouldContinue, std::string* error) {
    if (!fixed_) return Fail(error, "MOSS local decoder 未初始化");

    std::vector<int32_t> seen(static_cast<size_t>(nVq_ * codebookSize_), 0);
    for (int channel = 0; channel < nVq_; ++channel) {
        for (int32_t token : previousSets_[static_cast<size_t>(channel)]) {
            if (token >= 0 && token < codebookSize_) {
                seen[static_cast<size_t>(channel * codebookSize_ + token)] = 1;
            }
        }
    }

    const int64_t hiddenShape[2] = {1, static_cast<int64_t>(hidden.size())};
    const int64_t scalarShape[1] = {1};
    const int64_t randomShape[2] = {1, nVq_};
    const int64_t seenShape[3] = {1, nVq_, codebookSize_};
    float assistantRandom = sampler_.Uniform();
    std::vector<float> audioRandom(static_cast<size_t>(nVq_));
    for (float& value : audioRandom) value = sampler_.Uniform();

    const auto inputNative = fixed_->InputNames();
    std::vector<Ort::Value> inputs;
    inputs.reserve(inputNative.size());
    for (const char* name : inputNative) {
        const std::string key(name);
        if (key == "global_hidden") {
            inputs.emplace_back(Ort::Value::CreateTensor<float>(
                fixed_->Memory(), const_cast<float*>(hidden.data()), hidden.size(), hiddenShape, 2));
        } else if (key == "repetition_seen_mask") {
            inputs.emplace_back(Ort::Value::CreateTensor<int32_t>(
                fixed_->Memory(), seen.data(), seen.size(), seenShape, 3));
        } else if (key == "assistant_random_u") {
            inputs.emplace_back(Ort::Value::CreateTensor<float>(
                fixed_->Memory(), &assistantRandom, 1, scalarShape, 1));
        } else if (key == "audio_random_u") {
            inputs.emplace_back(Ort::Value::CreateTensor<float>(
                fixed_->Memory(), audioRandom.data(), audioRandom.size(), randomShape, 2));
        } else {
            inputs.emplace_back(nullptr);
        }
    }

    const auto onnx = meta_->Get("onnx");
    // Keep the std::string storage alive for the whole Run call.
    std::vector<std::string> outputNamesStorage;
    for (const auto& name : onnx->Get("local_fixed_sampled_frame_output_names")->AsArray())
        outputNamesStorage.push_back(name->AsString());
    std::vector<const char*> outputNames;
    for (const auto& name : outputNamesStorage) outputNames.push_back(name.c_str());

    Ort::RunOptions options;
    std::vector<Ort::Value> outputs;
    try {
        outputs = fixed_->Session().Run(options, inputNative.data(), inputs.data(),
                                        inputs.size(), outputNames.data(), outputNames.size());
    } catch (const std::exception& e) {
        if (error) *error = std::string("fixed frame 推理失败：") + e.what();
        return false;
    }
    if (outputs.size() < 2) return Fail(error, "fixed frame 输出不足");

    const int32_t* tokens = outputs[1].GetTensorData<int32_t>();
    const size_t count = outputs[1].GetTensorTypeAndShapeInfo().GetElementCount();
    frame.assign(tokens, tokens + std::min(count, static_cast<size_t>(nVq_)));
    shouldContinue = *outputs[0].GetTensorData<int32_t>() != 0;

    for (int channel = 0; channel < static_cast<int>(frame.size()); ++channel)
        previousSets_[static_cast<size_t>(channel)].insert(frame[static_cast<size_t>(channel)]);
    return true;
}

bool MossLocalDecoder::GenerateFrameFull(const std::vector<float>& hidden,
                                         std::vector<int32_t>& frame,
                                         bool& shouldContinue, std::string* error) {
    if (!cached_) return Fail(error, "MOSS local decoder 未初始化");

    const auto defaults = manifest_->Get("generation_defaults");
    MossSampleParams textParams;
    textParams.temperature = static_cast<float>(defaults->Get("text_temperature")->AsNumber());
    textParams.topP = static_cast<float>(defaults->Get("text_top_p")->AsNumber());
    textParams.topK = defaults->Get("text_top_k")->AsInt();
    MossSampleParams audioParams;
    audioParams.temperature = static_cast<float>(defaults->Get("audio_temperature")->AsNumber());
    audioParams.topP = static_cast<float>(defaults->Get("audio_top_p")->AsNumber());
    audioParams.topK = defaults->Get("audio_top_k")->AsInt();
    audioParams.repetitionPenalty = static_cast<float>(
        defaults->Get("audio_repetition_penalty")->AsNumber());

    auto runCached = [&](int32_t textToken, int32_t audioToken, int32_t channel,
                         int32_t stepType, std::vector<float>& textLogits,
                         std::vector<float>& audioLogits) -> bool {
        const auto onnx = meta_->Get("onnx");
        std::vector<std::string> inputNamesStorage;
        for (const auto& name : onnx->Get("local_cached_input_names")->AsArray())
            inputNamesStorage.push_back(name->AsString());
        std::vector<std::string> outputNamesStorage;
        for (const auto& name : onnx->Get("local_cached_output_names")->AsArray())
            outputNamesStorage.push_back(name->AsString());

        const int64_t hiddenShape[2] = {1, static_cast<int64_t>(hidden.size())};
        const int64_t scalarShape[1] = {1};
        const int64_t pastShape[4] = {1, localPastLength_, 12, 64};
        int32_t textValue = textToken, audioValue = audioToken;
        int32_t channelValue = channel, stepValue = stepType;
        int32_t lengthValue = static_cast<int32_t>(localPastLength_);

        const auto inputsNative = cached_->InputNames();
        std::vector<Ort::Value> inputs;
        inputs.reserve(inputsNative.size());
        size_t pastIndex = 0;
        for (const char* native : inputsNative) {
            const std::string key(native);
            if (key == "global_hidden") {
                inputs.emplace_back(Ort::Value::CreateTensor<float>(
                    cached_->Memory(), const_cast<float*>(hidden.data()), hidden.size(), hiddenShape, 2));
            } else if (key == "text_token_id") {
                inputs.emplace_back(Ort::Value::CreateTensor<int32_t>(
                    cached_->Memory(), &textValue, 1, scalarShape, 1));
            } else if (key == "audio_token_id") {
                inputs.emplace_back(Ort::Value::CreateTensor<int32_t>(
                    cached_->Memory(), &audioValue, 1, scalarShape, 1));
            } else if (key == "channel_index") {
                inputs.emplace_back(Ort::Value::CreateTensor<int32_t>(
                    cached_->Memory(), &channelValue, 1, scalarShape, 1));
            } else if (key == "step_type") {
                inputs.emplace_back(Ort::Value::CreateTensor<int32_t>(
                    cached_->Memory(), &stepValue, 1, scalarShape, 1));
            } else if (key == "past_valid_lengths") {
                inputs.emplace_back(Ort::Value::CreateTensor<int32_t>(
                    cached_->Memory(), &lengthValue, 1, scalarShape, 1));
            } else if (pastIndex < localPast_.size()) {
                auto& buffer = localPast_[pastIndex++];
                static float emptyPast = 0.0f;
                float* data = buffer.empty() ? &emptyPast : buffer.data();
                inputs.emplace_back(Ort::Value::CreateTensor<float>(
                    cached_->Memory(), data, buffer.size(), pastShape, 4));
            } else {
                inputs.emplace_back(nullptr);
            }
        }

        std::vector<const char*> outputNames;
        for (const auto& name : outputNamesStorage) outputNames.push_back(name.c_str());
        Ort::RunOptions options;
        std::vector<Ort::Value> outputs;
        try {
            outputs = cached_->Session().Run(options, inputsNative.data(), inputs.data(),
                                             inputs.size(), outputNames.data(), outputNames.size());
        } catch (const std::exception& e) {
            if (error) *error = std::string("local cached step 失败：") + e.what();
            return false;
        }
        if (outputs.size() < 4) {
            if (error) *error = "local cached step 输出不足";
            return false;
        }
        const float* textData = outputs[0].GetTensorData<float>();
        const float* audioData = outputs[1].GetTensorData<float>();
        const size_t textCount = outputs[0].GetTensorTypeAndShapeInfo().GetElementCount();
        const size_t audioCount = outputs[1].GetTensorTypeAndShapeInfo().GetElementCount();
        textLogits.assign(textData, textData + textCount);
        audioLogits.assign(audioData, audioData + audioCount);

        for (size_t i = 2; i < outputs.size() && i - 2 < localPast_.size(); ++i) {
            const float* data = outputs[i].GetTensorData<float>();
            const size_t count = outputs[i].GetTensorTypeAndShapeInfo().GetElementCount();
            localPast_[i - 2].assign(data, data + count);
        }
        ++localPastLength_;
        return true;
    };

    std::vector<float> textLogits, audioLogits;
    if (!runCached(0, 0, 0, 0, textLogits, audioLogits)) return false;
    const int32_t candidates[2] = {assistantSlot_, audioEnd_};
    float candidateScores[2] = {textLogits[static_cast<size_t>(assistantSlot_)],
                                textLogits[static_cast<size_t>(audioEnd_)]};
    int32_t sampledText = candidates[sampler_.Sample(candidateScores, 2, {}, textParams)];
    if (sampledText != assistantSlot_) {
        shouldContinue = false;
        return true;
    }

    frame.clear();
    if (!runCached(sampledText, 0, 0, 1, textLogits, audioLogits)) return false;
    auto channelLogits = [&](int channel) -> std::vector<float> {
        const size_t begin = static_cast<size_t>(channel) * static_cast<size_t>(codebookSize_);
        std::vector<float> result(audioLogits.begin() + begin,
                                  audioLogits.begin() + begin + codebookSize_);
        return result;
    };
    {
        auto logits = channelLogits(0);
        int32_t token = sampler_.Sample(
            logits.data(), logits.size(),
            std::vector<int32_t>(previousSets_[0].begin(), previousSets_[0].end()), audioParams);
        frame.push_back(token);
        previousSets_[0].insert(token);
    }
    for (int channel = 1; channel < nVq_; ++channel) {
        if (!runCached(0, frame.back(), channel - 1, 2, textLogits, audioLogits)) return false;
        auto logits = channelLogits(channel);
        int32_t token = sampler_.Sample(
            logits.data(), logits.size(),
            std::vector<int32_t>(previousSets_[static_cast<size_t>(channel)].begin(),
                                 previousSets_[static_cast<size_t>(channel)].end()), audioParams);
        frame.push_back(token);
        previousSets_[static_cast<size_t>(channel)].insert(token);
    }
    shouldContinue = true;
    return true;
}

} // namespace earthvo
