// SPDX-License-Identifier: MIT
#include "MossSmokeTest.h"

#include "Json.h"
#include "ModelPaths.h"
#include "MossEngine.h"
#include "MossGlobalDecoder.h"
#include "Utf8.h"
#include "WavWriter.h"

#include <cstdio>
#include <fstream>
#include <iterator>

namespace earthvo {
namespace {

std::string ReadText(const std::wstring& path) {
    std::ifstream file(path, std::ios::binary);
    if (!file) return {};
    return {std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
}

} // namespace

bool RunMossSmokeTest() {
    const ModelPaths paths = ResolveModelPaths();
    std::string error;
    auto manifest = Json::Parse(ReadText(paths.mossManifest), &error);
    if (!manifest) {
        std::printf("[moss] manifest 加载失败：%s\n", error.c_str());
        return false;
    }
    auto meta = Json::Parse(ReadText(paths.mossTtsMeta), &error);
    if (!meta) {
        std::printf("[moss] meta 加载失败：%s\n", error.c_str());
        return false;
    }

    MossTokenizer tokenizer;
    if (!tokenizer.Load(paths.mossVocab, &error)) {
        std::printf("[moss] 词表加载失败：%s (%s)\n", error.c_str(),
                    WideToUtf8(paths.mossVocab).c_str());
        return false;
    }
    std::printf("[moss] 词表加载：%zu pieces\n", tokenizer.PieceCount());

    std::vector<int32_t> tokens;
    if (!tokenizer.Encode(L"欢迎使用 Earthvo。中文合成由 MOSS-TTS-Nano 完成。", tokens, &error)) {
        std::printf("[moss] 分词失败：%s\n", error.c_str());
        return false;
    }
    std::printf("[moss] 文本 token：%zu 个 ", tokens.size());
    for (int32_t id : tokens) std::printf("%d ", id);
    std::printf("\n");

    MossTextFrontend frontend;
    if (!frontend.Initialize(tokenizer, manifest, meta, &error)) {
        std::printf("[moss] 文本前端初始化失败：%s\n", error.c_str());
        return false;
    }

    const auto voices = manifest->Get("builtin_voices")->AsArray();
    if (voices.empty()) {
        std::printf("[moss] manifest 没有内置音色\n");
        return false;
    }
    std::vector<std::vector<int32_t>> promptCodes;
    for (const auto& row : voices.front()->Get("prompt_audio_codes")->AsArray())
        promptCodes.push_back(row->AsIntArray());

    MossRequest request;
    if (!frontend.BuildRequest(L"欢迎使用 Earthvo。中文合成由 MOSS-TTS-Nano 完成。",
                               promptCodes, request, &error)) {
        std::printf("[moss] 请求构建失败：%s\n", error.c_str());
        return false;
    }
    std::printf("[moss] prefill rows：%zu，文本 token：%zu\n",
                request.inputIds.size(), request.textTokenIds.size());

    MossGlobalDecoder decoder;
    if (!decoder.Initialize(paths.mossTtsRoot, meta, &error)) {
        std::printf("[moss] global decoder 初始化失败：%s\n", error.c_str());
        return false;
    }
    GlobalState state;
    if (!decoder.Prefill(request, state, &error)) {
        std::printf("[moss] prefill 失败：%s\n", error.c_str());
        return false;
    }
    std::printf("[moss] prefill OK：hidden=%zu，KV=%zu，valid=%lld\n",
                state.hidden.size(), state.past.size(),
                static_cast<long long>(state.validLength));

    const auto config = meta->Get("model_config");
    const int nVq = config->Get("n_vq")->AsInt();
    const int audioPad = config->Get("audio_pad_token_id")->AsInt();
    std::vector<int32_t> frame(static_cast<size_t>(nVq), audioPad);
    GlobalState next;
    if (!decoder.DecodeStep(frame, state, next, &error)) {
        std::printf("[moss] decode_step 失败：%s\n", error.c_str());
        return false;
    }
    std::printf("[moss] decode_step OK：hidden=%zu，KV=%zu，valid=%lld\n",
                next.hidden.size(), next.past.size(),
                static_cast<long long>(next.validLength));

    // Full P4 pipeline: text -> frames -> 48 kHz stereo WAV.
    MossEngine engine(paths);
    if (!engine.Initialize(&error)) {
        std::printf("[moss] engine 初始化失败：%s\n", error.c_str());
        return false;
    }
    auto cancel = std::make_shared<std::atomic<bool>>(false);
    const TtsResult result = engine.Synthesize(
        L"欢迎使用 Earthvo，这是一款本地语音合成工作台。", "自然女声", 1.0f,
        [](int) {}, cancel, &error);
    if (!result.ok) {
        std::printf("[moss] 合成失败：%s\n", error.c_str());
        return false;
    }
    const std::wstring output = JoinPath(ExeDirectory(), L"earthvo_smoke_moss.wav");
    if (!WriteWavPcm16(output, result.audio.pcm, result.audio.sampleRate,
                       result.audio.channels, &error)) {
        std::printf("[moss] WAV 写出失败：%s\n", error.c_str());
        return false;
    }
    const double seconds = static_cast<double>(result.audio.pcm.size()) /
                           static_cast<double>(result.audio.sampleRate * result.audio.channels);
    std::printf("[moss] 合成成功：%.2f s @ %d Hz / %d ch，RTF %.3f\n", seconds,
                result.audio.sampleRate, result.audio.channels, result.rtf);
    std::printf("[moss] WAV: %s\n", WideToUtf8(output).c_str());
    std::printf("[moss] PASS\n");
    return true;
}

} // namespace earthvo
