// SPDX-License-Identifier: MIT
#include "MossSmokeTest.h"

#include "AacEncoder.h"
#include "Json.h"
#include "ModelPaths.h"
#include "MossEngine.h"
#include "MossGlobalDecoder.h"
#include "Utf8.h"
#include "VoiceprintStore.h"
#include "WavReader.h"
#include "WavWriter.h"

#include <algorithm>
#include <cmath>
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

std::wstring SampleDirectory() {
#if defined(EARTHVO_SAMPLE_DIR)
    return EARTHVO_SAMPLE_DIR;
#else
    return JoinPath(ExeDirectory(), L"sample");
#endif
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

    // P5: reference WAV -> 48 kHz stereo -> codec encode -> prompt codes -> store.
    const std::wstring sampleDir = SampleDirectory();
    CreateDirectoryW(sampleDir.c_str(), nullptr);
    const std::wstring reference = JoinPath(sampleDir, L"clone_reference.wav");
    std::vector<float> referencePcm(static_cast<size_t>(48000) * 2 * 5);
    for (size_t sampleFrame = 0; sampleFrame < 48000 * 5; ++sampleFrame) {
        const double t = static_cast<double>(sampleFrame) / 48000.0;
        const float value = static_cast<float>(0.12 * std::sin(2.0 * 3.141592653589793 * 220.0 * t));
        referencePcm[sampleFrame * 2] = value;
        referencePcm[sampleFrame * 2 + 1] = value * 0.8f;
    }
    if (!WriteWavPcm16(reference, referencePcm, 48000, 2, &error)) {
        std::printf("[moss] 参考 WAV 写出失败：%s\n", error.c_str());
        return false;
    }

    VoiceprintProfile profile;
    auto analyzeCancel = std::make_shared<std::atomic<bool>>(false);
    if (!engine.AnalyzeVoiceprint(reference, "smoke_clone", true, profile,
                                  [](int) {}, analyzeCancel, &error)) {
        std::printf("[moss] 声纹分析失败：%s\n", error.c_str());
        return false;
    }
    if (profile.promptCodes.empty() ||
        profile.promptCodes.front().size() != static_cast<size_t>(nVq)) {
        std::printf("[moss] 声纹 prompt codes 维度错误\n");
        return false;
    }
    std::printf("[moss] 声纹分析：%zu 帧 × %d RVQ，%.1fs，ID=%s\n",
                profile.promptCodes.size(), nVq, profile.durationSeconds, profile.id.c_str());

    MossRequest cloneRequest;
    if (!frontend.BuildRequest(L"声音克隆冒烟测试。", profile.promptCodes, cloneRequest, &error)) {
        std::printf("[moss] 克隆请求构建失败：%s\n", error.c_str());
        return false;
    }
    std::printf("[moss] 克隆请求 prefill rows：%zu\n", cloneRequest.inputIds.size());

    const std::wstring storePath = JoinPath(JoinPath(sampleDir, L"voiceprints"),
                                            L"voiceprints.json");
    auto store = std::make_shared<VoiceprintStore>(storePath);
    if (!store->Add(profile, &error)) {
        std::printf("[moss] 声纹库写入失败：%s\n", error.c_str());
        return false;
    }
    VoiceprintStore reloaded(store->Path());
    const auto* restored = reloaded.Load(&error) ? reloaded.Find(profile.id) : nullptr;
    if (!restored || restored->promptCodes.size() != profile.promptCodes.size()) {
        std::printf("[moss] 声纹库回读失败：%s\n", error.c_str());
        return false;
    }
    std::printf("[moss] 声纹库回读 OK：%zu 条\n", reloaded.All().size());

    engine.SetVoiceprintStore(store);
    auto cloneCancel = std::make_shared<std::atomic<bool>>(false);
    const TtsResult cloneResult = engine.Synthesize(
        L"声音克隆样本：欢迎使用 Earthvo，这是本地声纹克隆生成的音频。",
        profile.id, 1.0f, [](int) {}, cloneCancel, &error);
    if (!cloneResult.ok) {
        std::printf("[moss] 克隆合成失败：%s\n", error.c_str());
        return false;
    }
    const std::wstring cloneOutput = JoinPath(sampleDir, L"clone_output.wav");
    if (!WriteWavPcm16(cloneOutput, cloneResult.audio.pcm,
                       cloneResult.audio.sampleRate, cloneResult.audio.channels, &error)) {
        std::printf("[moss] 克隆样本写出失败：%s\n", error.c_str());
        return false;
    }
    std::printf("[moss] 克隆样本：%s（参考：%s）\n",
                WideToUtf8(cloneOutput).c_str(), WideToUtf8(reference).c_str());

    const std::wstring aacPath = JoinPath(sampleDir, L"clone_output.m4a");
    std::vector<int16_t> pcm16;
    pcm16.reserve(cloneResult.audio.pcm.size());
    for (float sample : cloneResult.audio.pcm) {
        const float clamped = std::clamp(sample, -1.0f, 1.0f);
        pcm16.push_back(static_cast<int16_t>(clamped < 0 ? clamped * 32768.0f
                                                        : clamped * 32767.0f));
    }
    AacEncoder aac;
    if (!aac.Initialize(aacPath, cloneResult.audio.sampleRate, cloneResult.audio.channels,
                        192, &error) ||
        !aac.EncodePcm16(pcm16, &error) || !aac.Finalize(&error)) {
        std::printf("[moss] AAC 编码失败：%s\n", error.c_str());
        return false;
    }
    std::printf("[moss] AAC 样本：%s\n", WideToUtf8(aacPath).c_str());

    std::printf("[moss] PASS\n");
    return true;
}

} // namespace earthvo
