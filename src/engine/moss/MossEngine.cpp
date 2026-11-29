// SPDX-License-Identifier: MIT
#include "MossEngine.h"

#include "Utf8.h"
#include "VoiceprintAudio.h"
#include "VoiceprintStore.h"
#include "WavReader.h"

#include <atomic>
#include <chrono>
#include <fstream>
#include <iterator>

namespace earthvo {
namespace {

std::string ReadText(const std::wstring& path) {
    std::ifstream file(path, std::ios::binary);
    if (!file) return {};
    return {std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
}

bool Fail(std::string* error, const char* message) {
    if (error) *error = message;
    return false;
}

} // namespace

MossEngine::MossEngine(ModelPaths paths) : paths_(std::move(paths)) {}

bool MossEngine::Initialize(std::string* error) {
    if (initialized_) return true;

    std::string parseError;
    manifest_ = Json::Parse(ReadText(paths_.mossManifest), &parseError);
    if (!manifest_) {
        if (error) *error = "MOSS manifest 解析失败：" + parseError;
        return false;
    }
    ttsMeta_ = Json::Parse(ReadText(paths_.mossTtsMeta), &parseError);
    if (!ttsMeta_) {
        if (error) *error = "MOSS meta 解析失败：" + parseError;
        return false;
    }
    codecMeta_ = Json::Parse(ReadText(paths_.mossCodecMeta), &parseError);
    if (!codecMeta_) {
        if (error) *error = "MOSS codec meta 解析失败：" + parseError;
        return false;
    }

    if (!tokenizer_.Load(paths_.mossVocab, error)) return false;
    if (!frontend_.Initialize(tokenizer_, manifest_, ttsMeta_, error)) return false;
    if (!global_.Initialize(paths_.mossTtsRoot, ttsMeta_, error)) return false;
    if (!local_.Initialize(paths_.mossTtsRoot, ttsMeta_, manifest_, error)) return false;
    if (!codec_.Initialize(paths_.mossCodecRoot, codecMeta_, error)) return false;

    initialized_ = true;
    return true;
}

std::vector<std::vector<int32_t>> MossEngine::ResolvePromptCodes(const std::string& voice) const {
    if (voiceprintStore_) {
        if (const auto* profile = voiceprintStore_->Find(voice);
            profile && !profile->promptCodes.empty()) {
            return profile->promptCodes;
        }
        if (voice == "参考音频克隆" && !voiceprintStore_->All().empty()) {
            const auto& first = voiceprintStore_->All().front();
            if (!first.promptCodes.empty()) return first.promptCodes;
        }
    }

    std::string desired = voice;
    if (desired == "自然女声" || desired == "Xiaoyu") {
        desired = "Xiaoyu";
    } else if (desired == "自然男声" || desired == "Junhao") {
        desired = "Junhao";
    } else if (desired == "参考音频克隆") {
        desired = "Xiaoyu";
    }

    const std::shared_ptr<Json> builtin = manifest_ ? manifest_->Get("builtin_voices") : nullptr;
    const auto& voices = builtin ? builtin->AsArray() : std::vector<std::shared_ptr<Json>>();
    for (const auto& row : voices) {
        if (row->Get("voice")->AsString() == desired) {
            std::vector<std::vector<int32_t>> codes;
            for (const auto& frame : row->Get("prompt_audio_codes")->AsArray())
                codes.push_back(frame->AsIntArray());
            return codes;
        }
    }
    if (!voices.empty()) {
        std::vector<std::vector<int32_t>> codes;
        for (const auto& frame : voices.front()->Get("prompt_audio_codes")->AsArray())
            codes.push_back(frame->AsIntArray());
        return codes;
    }
    return {};
}

bool MossEngine::AnalyzeVoiceprint(const std::wstring& wavPath, const std::string& name,
                                   bool consent, VoiceprintProfile& out,
                                   const ProgressCallback& progress, const CancelFlag& cancel,
                                   std::string* error) {
    if (!initialized_ && !Initialize(error)) return false;
    if (!consent) return Fail(error, "请先确认拥有参考音频的合法使用权");
    if (cancel && cancel->load()) return Fail(error, "已取消");

    WavData wav;
    if (!ReadWav(wavPath, wav, error)) return false;
    if (progress) progress(20);
    if (cancel && cancel->load()) return Fail(error, "已取消");

    VoiceprintAudio audio;
    if (!PrepareVoiceprintAudio(wav, SampleRate(), Channels(), audio, error)) return false;
    if (progress) progress(45);
    if (cancel && cancel->load()) return Fail(error, "已取消");

    std::vector<std::vector<int32_t>> codes;
    if (!codec_.Encode(audio.pcm, audio.sampleRate, audio.channels, codes, error)) return false;
    if (codes.empty()) return Fail(error, "参考音频没有产生声纹帧");
    if (progress) progress(90);
    if (cancel && cancel->load()) return Fail(error, "已取消");

    static std::atomic<uint64_t> sequence{0};
    const auto ticks = static_cast<uint64_t>(
        std::chrono::steady_clock::now().time_since_epoch().count());
    out.id = "vp_" + std::to_string(ticks) + "_" +
             std::to_string(sequence.fetch_add(1, std::memory_order_relaxed));
    out.name = name.empty() ? "参考声纹" : name;
    out.sourcePath = WideToUtf8(wavPath);
    out.promptCodes = std::move(codes);
    out.durationSeconds = audio.durationSeconds;
    out.sampleRate = audio.sampleRate;
    out.channels = audio.channels;
    out.promptFrameCount = static_cast<int>(out.promptCodes.size());
    out.numQuantizers = static_cast<int>(out.promptCodes.front().size());
    out.consent = consent;
    if (progress) progress(100);
    return true;
}

TtsResult MossEngine::Synthesize(const std::wstring& text, const std::string& voice, float speed,
                                 const ProgressCallback& progress, const CancelFlag& cancel,
                                 std::string* error) {
    TtsResult result;
    (void)speed; // MOSS does not expose a speed input in the exported graphs.
    if (!initialized_ && !Initialize(error)) return result;
    local_.Reset();

    const auto started = std::chrono::steady_clock::now();
    const auto promptCodes = ResolvePromptCodes(voice);
    if (promptCodes.empty()) {
        if (error) *error = "找不到内置声纹的 prompt codes";
        return result;
    }

    MossRequest request;
    if (!frontend_.BuildRequest(text, promptCodes, request, error)) return result;
    if (progress) progress(5);

    GlobalState state;
    if (!global_.Prefill(request, state, error)) return result;
    if (progress) progress(12);

    const auto defaults = manifest_->Get("generation_defaults");
    const int maxFrames = defaults->Get("max_new_frames")->AsInt();
    const bool fixedMode = defaults->Get("sample_mode")->AsString() == "fixed";

    std::vector<std::vector<int32_t>> frames;
    frames.reserve(static_cast<size_t>(maxFrames));
    for (int step = 0; step < maxFrames; ++step) {
        if (cancel && cancel->load()) {
            if (error) *error = "已取消";
            return result;
        }
        std::vector<int32_t> frame;
        bool shouldContinue = false;
        const bool ok = fixedMode
            ? local_.GenerateFrameFixed(state.hidden, frame, shouldContinue, error)
            : local_.GenerateFrameFull(state.hidden, frame, shouldContinue, error);
        if (!ok) return result;
        if (!shouldContinue || frame.empty()) break;

        frames.push_back(std::move(frame));
        GlobalState next;
        if (!global_.DecodeStep(frames.back(), state, next, error)) return result;
        state = std::move(next);

        if (progress) progress(12 + static_cast<int>(88 * (step + 1) / maxFrames));
    }

    if (frames.empty()) {
        if (error) *error = "未生成任何音频帧";
        return result;
    }
    if (progress) progress(96);

    std::vector<float> pcm;
    if (!codec_.DecodeFull(frames, pcm, error)) return result;
    result.audio.pcm = std::move(pcm);
    result.audio.sampleRate = SampleRate();
    result.audio.channels = Channels();
    result.ok = !result.audio.pcm.empty();
    if (progress) progress(100);

    const double elapsed = std::chrono::duration<double>(
        std::chrono::steady_clock::now() - started).count();
    const double seconds = static_cast<double>(result.audio.pcm.size()) /
                           static_cast<double>(std::max(1, SampleRate() * Channels()));
    result.rtf = elapsed > 0.0 ? elapsed / std::max(seconds, 0.001) : 0.0;
    if (!result.ok && error) *error = "生成的音频为空";
    return result;
}

} // namespace earthvo
