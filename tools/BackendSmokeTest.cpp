// SPDX-License-Identifier: MIT
#include "BackendSmokeTest.h"

#include "KokoroEngine.h"
#include "WavReader.h"
#include "WavWriter.h"
#include "WasapiPlayer.h"
#include "Utf8.h"

#include <windows.h>

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <thread>
#include <vector>

namespace earthvo {
namespace {

void Log(const char* message) { std::printf("[smoke] %s\n", message); }

} // namespace

bool RunBackendSmokeTest() {
    bool ok = true;

    // 1. WAV round-trip (pure data path, no device needed).
    {
        std::vector<float> samples;
        for (int i = 0; i < 2400; ++i) {
            const float phase = 2.0f * 3.14159265f * 440.0f * i / 24000.0f;
            samples.push_back(std::sin(phase) * 0.5f);
        }
        const std::wstring path = JoinPath(ExeDirectory(), L"earthvo_smoke.wav");
        if (!WriteWavPcm16(path, samples, 24000, 1)) {
            Log("WAV 写出失败");
            ok = false;
        } else {
            WavData readBack;
            std::string error;
            if (!ReadWav(path, readBack, &error) || readBack.sampleRate != 24000 ||
                readBack.channels != 1 || readBack.pcm.empty()) {
                std::printf("[smoke] WAV 回读失败：%s\n", error.c_str());
                ok = false;
            } else {
                std::printf("[smoke] WAV 回读成功：%zu samples @ %d Hz\n",
                            readBack.pcm.size(), readBack.sampleRate);
            }
            DeleteFileW(path.c_str());
        }
    }

    // 2. Kokoro English pipeline: text -> IPA -> tokens -> ORT -> WAV.
    {
        const ModelPaths paths = ResolveModelPaths();
        std::printf("[smoke] model root: %s\n", WideToUtf8(paths.root).c_str());
        KokoroEngine engine(paths);
        std::string error;
        const auto started = std::chrono::steady_clock::now();
        if (!engine.Initialize(&error)) {
            std::printf("[smoke] Kokoro 初始化失败：%s\n", error.c_str());
            return false;
        }
        Log("Kokoro 初始化成功（ORT + tokenizer + espeak-ng）");

        std::string kokoroVoice = "af_heart";
        const DWORD voiceLength = GetEnvironmentVariableW(
            L"EARTHVO_SMOKE_KOKORO_VOICE", nullptr, 0);
        if (voiceLength > 0) {
            std::wstring requested(voiceLength, L'\0');
            GetEnvironmentVariableW(L"EARTHVO_SMOKE_KOKORO_VOICE", requested.data(), voiceLength);
            if (!requested.empty() && requested.back() == L'\0') requested.pop_back();
            if (!requested.empty()) kokoroVoice = WideToUtf8(requested);
        }
        std::printf("[smoke] Kokoro 音色：%s\n", kokoroVoice.c_str());

        std::wstring kokoroText = L"Life is like a box of chocolates.";
        const DWORD textLength = GetEnvironmentVariableW(L"EARTHVO_SMOKE_TEXT", nullptr, 0);
        if (textLength > 0) {
            std::wstring requested(textLength, L'\0');
            GetEnvironmentVariableW(L"EARTHVO_SMOKE_TEXT", requested.data(), textLength);
            if (!requested.empty() && requested.back() == L'\0') requested.pop_back();
            if (!requested.empty()) kokoroText = requested;
        }

        auto cancel = std::make_shared<std::atomic<bool>>(false);
        const TtsResult result = engine.Synthesize(
            kokoroText, kokoroVoice, 1.0f,
            [](int) {}, cancel, &error);
        if (!result.ok) {
            std::printf("[smoke] Kokoro 合成失败：%s\n", error.c_str());
            ok = false;
        } else {
            const double seconds = static_cast<double>(result.audio.pcm.size()) / 24000.0;
            std::printf("[smoke] Kokoro 合成成功：%zu samples (%.2f s), RTF %.3f\n",
                        result.audio.pcm.size(), seconds, result.rtf);
            const std::wstring path = JoinPath(ExeDirectory(), L"earthvo_smoke_kokoro.wav");
            if (!WriteWavPcm16(path, result.audio.pcm, result.audio.sampleRate,
                               result.audio.channels, &error)) {
                std::printf("[smoke] 合成 WAV 写出失败：%s\n", error.c_str());
                ok = false;
            } else {
                std::printf("[smoke] 合成 WAV: %s\n", WideToUtf8(path).c_str());
            }

            const DWORD playFlag = GetEnvironmentVariableW(L"EARTHVO_SMOKE_PLAY", nullptr, 0);
            if (playFlag > 0) {
                WasapiPlayer player;
                std::string playError;
                if (!player.Play(result.audio.pcm, result.audio.sampleRate,
                                 result.audio.channels, &playError)) {
                    std::printf("[smoke] WASAPI 播放启动失败：%s\n", playError.c_str());
                    ok = false;
                } else {
                    Log("WASAPI 播放已启动");
                    while (player.IsPlaying()) std::this_thread::sleep_for(
                        std::chrono::milliseconds(50));
                    Log("WASAPI 播放结束");
                }
            }
        }
        (void)started;
    }

    std::printf("[smoke] %s\n", ok ? "PASS" : "FAIL");
    return ok;
}

} // namespace earthvo
