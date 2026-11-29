// SPDX-License-Identifier: MIT
#include "MossGlobalDecoder.h"

#include "Json.h"
#include "ModelPaths.h"
#include "Utf8.h"

#include <algorithm>
#include <numeric>

namespace earthvo {
namespace {

int IndexOf(const std::vector<std::string>& names, const std::string& wanted) {
    for (size_t i = 0; i < names.size(); ++i) {
        if (names[i] == wanted) return static_cast<int>(i);
    }
    return -1;
}

bool Fail(std::string* error, const char* message) {
    if (error) *error = message;
    return false;
}

void Flatten3D(const std::vector<std::vector<int32_t>>& rows, std::vector<int32_t>& data,
               std::vector<int64_t>& shape) {
    shape = {1, static_cast<int64_t>(rows.size()),
             rows.empty() ? 0 : static_cast<int64_t>(rows[0].size())};
    data.clear();
    data.reserve(static_cast<size_t>(shape[0] * shape[1] * shape[2]));
    for (const auto& row : rows) data.insert(data.end(), row.begin(), row.end());
}

} // namespace

bool MossGlobalDecoder::Initialize(const std::wstring& ttsRoot,
                                   const std::shared_ptr<Json>& meta,
                                   std::string* error) {
    meta_ = meta;
    if (!meta_) return Fail(error, "MOSS meta 未加载");

    const auto config = meta_->Get("model_config");
    const auto onnx = meta_->Get("onnx");
    if (!config || !onnx) return Fail(error, "MOSS meta 缺少 model_config/onnx");
    hiddenSize_ = config->Get("hidden_size")->AsInt();
    layers_ = config->Get("global_layers")->AsInt();
    heads_ = config->Get("global_heads")->AsInt();
    headDim_ = config->Get("head_dim")->AsInt();
    nVq_ = config->Get("n_vq")->AsInt();
    assistantSlot_ = config->Get("audio_assistant_slot_token_id")->AsInt();
    audioPad_ = config->Get("audio_pad_token_id")->AsInt();

    const auto files = meta_->Get("files");
    const std::wstring prefillPath = JoinPath(ttsRoot, Utf8ToWide(files->Get("prefill")->AsString()));
    const std::wstring decodePath = JoinPath(ttsRoot, Utf8ToWide(files->Get("decode_step")->AsString()));
    if (!FileExists(prefillPath) || !FileExists(decodePath))
        return Fail(error, "找不到 MOSS prefill/decode_step 模型");

    const auto prefillArray = onnx->Get("prefill_output_names");
    for (const auto& item : prefillArray->AsArray()) prefillOutputNames_.push_back(item->AsString());
    const auto decodeArray = onnx->Get("decode_input_names");
    for (const auto& item : decodeArray->AsArray()) decodeInputNames_.push_back(item->AsString());

    try {
        prefill_ = std::make_unique<OrtSession>(prefillPath, 2);
        decode_ = std::make_unique<OrtSession>(decodePath, 2);
    } catch (const std::exception& e) {
        if (error) *error = std::string("MOSS ORT 初始化失败：") + e.what();
        return false;
    }
    return true;
}

bool MossGlobalDecoder::Prefill(const MossRequest& request, GlobalState& out,
                                std::string* error) {
    if (!prefill_) return Fail(error, "MOSS global decoder 未初始化");
    if (request.inputIds.empty() || request.attentionMask.empty())
        return Fail(error, "MOSS 请求为空");

    std::vector<int32_t> ids;
    std::vector<int64_t> idsShape;
    Flatten3D(request.inputIds, ids, idsShape);

    std::vector<int32_t> mask;
    std::vector<int64_t> maskShape{1, static_cast<int64_t>(request.inputIds.size())};
    for (int32_t value : request.attentionMask[0]) mask.push_back(value);

    const auto inputNative = prefill_->InputNames();
    std::vector<std::string> inputNames;
    for (const char* name : inputNative) inputNames.emplace_back(name);
    std::vector<Ort::Value> inputs;
    inputs.reserve(inputNames.size());
    for (const auto& name : inputNames) {
        if (name == "input_ids") {
            inputs.emplace_back(Ort::Value::CreateTensor<int32_t>(
                prefill_->Memory(), ids.data(), ids.size(), idsShape.data(), idsShape.size()));
        } else if (name == "attention_mask") {
            inputs.emplace_back(Ort::Value::CreateTensor<int32_t>(
                prefill_->Memory(), mask.data(), mask.size(), maskShape.data(), maskShape.size()));
        } else {
            inputs.emplace_back(nullptr);
        }
    }

    std::vector<const char*> outputNames;
    for (const auto& name : prefillOutputNames_) outputNames.push_back(name.c_str());
    Ort::RunOptions options;
    std::vector<Ort::Value> outputs;
    try {
        outputs = prefill_->Session().Run(options, inputNative.data(), inputs.data(),
                                          inputs.size(), outputNames.data(), outputNames.size());
    } catch (const std::exception& e) {
        if (error) *error = std::string("MOSS prefill 失败：") + e.what();
        return false;
    }
    if (outputs.size() < prefillOutputNames_.size() || outputs.empty())
        return Fail(error, "MOSS prefill 输出数量不足");

    const size_t hiddenIndex = static_cast<size_t>(IndexOf(prefillOutputNames_, "global_hidden"));
    const float* hidden = outputs[hiddenIndex].GetTensorData<float>();
    const auto hiddenShape = outputs[hiddenIndex].GetTensorTypeAndShapeInfo().GetShape();
    if (hiddenShape.size() != 3) return Fail(error, "MOSS global_hidden 形状错误");
    const int64_t seq = hiddenShape[1];
    const int64_t width = hiddenShape[2];
    out.hidden.assign(hidden + (seq - 1) * width, hidden + seq * width);
    hiddenSize_ = static_cast<int>(width);

    out.past.clear();
    out.past.reserve(prefillOutputNames_.size() - 1);
    for (size_t i = 1; i < prefillOutputNames_.size(); ++i) {
        const float* data = outputs[i].GetTensorData<float>();
        const size_t count = outputs[i].GetTensorTypeAndShapeInfo().GetElementCount();
        out.past.emplace_back(data, data + count);
    }
    out.validLength = static_cast<int64_t>(std::accumulate(
        request.attentionMask[0].begin(), request.attentionMask[0].end(), 0));
    return true;
}

bool MossGlobalDecoder::DecodeStep(const std::vector<int32_t>& frame,
                                   const GlobalState& in, GlobalState& out,
                                   std::string* error) {
    if (!decode_) return Fail(error, "MOSS global decoder 未初始化");
    if (in.past.size() != static_cast<size_t>(layers_ * 2))
        return Fail(error, "MOSS KV cache 数量错误");

    std::vector<int32_t> row(static_cast<size_t>(nVq_) + 1, audioPad_);
    row[0] = assistantSlot_;
    for (int i = 0; i < nVq_ && i < static_cast<int32_t>(frame.size()); ++i)
        row[static_cast<size_t>(i) + 1] = frame[static_cast<size_t>(i)];
    std::vector<int32_t> ids = row;
    const int64_t idsShape[3] = {1, 1, static_cast<int64_t>(row.size())};
    std::vector<int32_t> lengths = {static_cast<int32_t>(in.validLength)};
    const int64_t lengthShape[1] = {1};

    const auto inputNative = decode_->InputNames();
    std::vector<Ort::Value> inputs;
    inputs.reserve(decodeInputNames_.size());
    size_t pastIndex = 0;
    for (const char* name : inputNative) {
        const std::string key(name);
        if (key == "input_ids") {
            inputs.emplace_back(Ort::Value::CreateTensor<int32_t>(
                decode_->Memory(), ids.data(), ids.size(), idsShape, 3));
        } else if (key == "past_valid_lengths") {
            inputs.emplace_back(Ort::Value::CreateTensor<int32_t>(
                decode_->Memory(), lengths.data(), lengths.size(), lengthShape, 1));
        } else if (pastIndex < in.past.size()) {
            const int64_t shape[4] = {1, in.validLength, heads_, headDim_};
            inputs.emplace_back(Ort::Value::CreateTensor<float>(
                decode_->Memory(), const_cast<float*>(in.past[pastIndex].data()),
                in.past[pastIndex].size(), shape, 4));
            ++pastIndex;
        } else {
            inputs.emplace_back(nullptr);
        }
    }

    std::vector<const char*> outputNames;
    for (const auto& name : prefillOutputNames_) outputNames.push_back(name.c_str());
    Ort::RunOptions options;
    std::vector<Ort::Value> outputs;
    try {
        outputs = decode_->Session().Run(options, inputNative.data(), inputs.data(),
                                         inputs.size(), outputNames.data(), outputNames.size());
    } catch (const std::exception& e) {
        if (error) *error = std::string("MOSS decode_step 失败：") + e.what();
        return false;
    }
    if (outputs.size() < prefillOutputNames_.size()) return Fail(error, "MOSS decode 输出不足");

    const size_t hiddenIndex = static_cast<size_t>(IndexOf(prefillOutputNames_, "global_hidden"));
    const float* hidden = outputs[hiddenIndex].GetTensorData<float>();
    const size_t hiddenCount = outputs[hiddenIndex].GetTensorTypeAndShapeInfo().GetElementCount();
    out.hidden.assign(hidden + hiddenCount - static_cast<size_t>(hiddenSize_), hidden + hiddenCount);

    out.past.clear();
    out.past.reserve(prefillOutputNames_.size() - 1);
    for (size_t i = 1; i < prefillOutputNames_.size(); ++i) {
        const float* data = outputs[i].GetTensorData<float>();
        const size_t count = outputs[i].GetTensorTypeAndShapeInfo().GetElementCount();
        out.past.emplace_back(data, data + count);
    }
    out.validLength = in.validLength + 1;
    return true;
}

} // namespace earthvo
