// SPDX-License-Identifier: MIT
#include "WasapiPlayer.h"

#include "Resampler.h"

#include <windows.h>
#include <audioclient.h>
#include <mmdeviceapi.h>
#include <wrl/client.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <mutex>
#include <thread>

using Microsoft::WRL::ComPtr;

namespace earthvo {

struct WasapiPlayer::Impl {
    std::mutex mutex;
    std::thread worker;
    std::vector<float> source;
    int sampleRate = 0;
    int channels = 0;
    std::atomic<bool> running{false};
    std::atomic<bool> paused{false};
    std::atomic<bool> stopRequested{false};
    std::atomic<size_t> playedSamples{0};
    std::atomic<int> mixRate{0};
    std::atomic<int> mixChannels{0};

    bool IsPlaying() const { return running.load(); }

    void Stop() {
        stopRequested.store(true);
        paused.store(false);
        if (worker.joinable()) worker.join();
        running.store(false);
    }
};

WasapiPlayer::WasapiPlayer() : impl_(std::make_unique<Impl>()) {}
WasapiPlayer::~WasapiPlayer() { Stop(); }

void WasapiPlayer::Pause() {
    if (impl_->running.load()) impl_->paused.store(true);
}

void WasapiPlayer::Resume() {
    if (impl_->running.load()) impl_->paused.store(false);
}

void WasapiPlayer::Stop() { impl_->Stop(); }

bool WasapiPlayer::IsPlaying() const { return impl_->IsPlaying(); }

size_t WasapiPlayer::PlayedSamples() const { return impl_->playedSamples.load(); }

double WasapiPlayer::PlaybackSeconds() const {
    const int rate = impl_->mixRate.load();
    const int channels = impl_->mixChannels.load();
    if (rate <= 0 || channels <= 0) return 0.0;
    return static_cast<double>(impl_->playedSamples.load()) /
           static_cast<double>(rate * channels);
}

namespace {

std::vector<float> PreparePlaybackPcm(const std::vector<float>& pcm, int sampleRate,
                                      int channels) {
    if (pcm.empty() || sampleRate <= 0 || channels <= 0) return pcm;
    std::vector<float> result = pcm;

    // Kokoro output carries a small DC offset. Some players high-pass it before
    // rendering; do the same here so the speaker cone is not biased.
    double sum = 0.0;
    for (float value : result) sum += value;
    const float dc = static_cast<float>(sum / static_cast<double>(result.size()));
    for (float& value : result) value -= dc;

    // Short fades remove start/stop clicks without changing the WAV file.
    const size_t fadeSamples = static_cast<size_t>(sampleRate * channels * 0.005);
    const size_t fade = std::min(fadeSamples, result.size() / 2);
    for (size_t i = 0; i < fade; ++i) {
        const float gain = static_cast<float>(i) / static_cast<float>(fade);
        result[i] *= gain;
        result[result.size() - 1 - i] *= gain;
    }
    return result;
}

std::vector<float> ConvertForMixFormat(const std::vector<float>& pcm, int sampleRate,
                                       int channels, int targetRate, int targetChannels) {
    std::vector<float> data = pcm;
    if (sampleRate != targetRate) {
        data = ResampleInterleaved(data, channels, sampleRate, targetRate);
    }
    if (channels == targetChannels || data.empty()) return data;

    const size_t frames = data.size() / static_cast<size_t>(channels);
    std::vector<float> converted;
    converted.reserve(frames * static_cast<size_t>(targetChannels));
    for (size_t frame = 0; frame < frames; ++frame) {
        float mono = 0.0f;
        for (int channel = 0; channel < channels; ++channel) {
            mono += data[frame * static_cast<size_t>(channels) + static_cast<size_t>(channel)];
        }
        mono /= static_cast<float>(channels);
        for (int channel = 0; channel < targetChannels; ++channel) converted.push_back(mono);
    }
    return converted;
}

void RenderThread(WasapiPlayer::Impl* impl) {
    HRESULT hr = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    const bool comInitialized = SUCCEEDED(hr);

    bool success = false;
    do {
        ComPtr<IMMDeviceEnumerator> enumerator;
        hr = CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL,
                              IID_PPV_ARGS(&enumerator));
        if (FAILED(hr)) break;

        ComPtr<IMMDevice> device;
        hr = enumerator->GetDefaultAudioEndpoint(eRender, eMultimedia, &device);
        if (FAILED(hr)) break;

        ComPtr<IAudioClient> client;
        hr = device->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr, &client);
        if (FAILED(hr)) break;

        WAVEFORMATEX* mixFormatRaw = nullptr;
        hr = client->GetMixFormat(&mixFormatRaw);
        if (FAILED(hr)) break;
        const int mixRate = static_cast<int>(mixFormatRaw->nSamplesPerSec);
        const int mixChannels = static_cast<int>(mixFormatRaw->nChannels);
        const bool mixFloat = mixFormatRaw->wBitsPerSample == 32;
        impl->mixRate.store(mixRate);
        impl->mixChannels.store(mixChannels);

        hr = client->Initialize(AUDCLNT_SHAREMODE_SHARED, 0, 0, 0, mixFormatRaw, nullptr);
        CoTaskMemFree(mixFormatRaw);
        if (FAILED(hr)) break;

        UINT32 bufferFrames = 0;
        hr = client->GetBufferSize(&bufferFrames);
        if (FAILED(hr)) break;

        ComPtr<IAudioRenderClient> render;
        hr = client->GetService(IID_PPV_ARGS(&render));
        if (FAILED(hr)) break;

        {
            std::lock_guard<std::mutex> lock(impl->mutex);
            impl->source = ConvertForMixFormat(impl->source, impl->sampleRate,
                                               impl->channels, mixRate, mixChannels);
        }
        size_t tailFrames = 0;
        const size_t total = impl->source.size();
        const size_t channels = static_cast<size_t>(mixChannels);

        auto writeBuffer = [&](BYTE* target, size_t frames) {
            size_t position = impl->playedSamples.load();
            const size_t needed = frames * channels;
            const size_t remainingFrames =
                total > position ? (total - position) / channels : 0;
            const size_t playedFrames = std::min(frames, remainingFrames);
            if (mixFloat) {
                auto* output = reinterpret_cast<float*>(target);
                for (size_t i = 0; i < needed; ++i) {
                    float value = 0.0f;
                    if (!impl->paused.load() && position < total)
                        value = impl->source[position++];
                    output[i] = std::clamp(value, -1.0f, 1.0f);
                }
            } else {
                auto* output = reinterpret_cast<int16_t*>(target);
                for (size_t i = 0; i < needed; ++i) {
                    float value = 0.0f;
                    if (!impl->paused.load() && position < total)
                        value = impl->source[position++];
                    value = std::clamp(value, -1.0f, 1.0f);
                    output[i] = static_cast<int16_t>(
                        value >= 0.0f ? value * 32767.0f : value * 32768.0f);
                }
            }
            impl->playedSamples.store(position);
            return playedFrames < frames ? frames - playedFrames : 0;
        };

        // Prefill the first render buffer with real samples instead of starting
        // on silence; the delay before the first write was audible as a click.
        BYTE* initial = nullptr;
        hr = render->GetBuffer(bufferFrames, &initial);
        if (FAILED(hr)) break;
        tailFrames += writeBuffer(initial, bufferFrames);
        render->ReleaseBuffer(bufferFrames, 0);
        client->Start();

        using namespace std::chrono_literals;
        while (!impl->stopRequested.load()) {
            UINT32 padding = 0;
            if (FAILED(client->GetCurrentPadding(&padding))) break;
            const UINT32 available = bufferFrames > padding ? bufferFrames - padding : 0;
            if (available == 0) {
                std::this_thread::sleep_for(1ms);
                continue;
            }

            BYTE* data = nullptr;
            hr = render->GetBuffer(available, &data);
            if (FAILED(hr)) break;
            const size_t tailHere = writeBuffer(data, available);
            render->ReleaseBuffer(available, 0);

            if (!impl->paused.load()) tailFrames += tailHere;
            if (tailFrames >= static_cast<size_t>(bufferFrames) * 2) break;
            std::this_thread::sleep_for(1ms);
        }

        client->Stop();
        success = true;
    } while (false);

    if (comInitialized) CoUninitialize();
    impl->running.store(false);
    (void)success;
}

} // namespace

bool WasapiPlayer::Play(const std::vector<float>& pcm, int sampleRate, int channels,
                        std::string* error) {
    if (pcm.empty() || sampleRate <= 0 || channels <= 0) {
        if (error) *error = "没有可播放的音频";
        return false;
    }
    Stop();
    {
        std::lock_guard<std::mutex> lock(impl_->mutex);
        impl_->source = PreparePlaybackPcm(pcm, sampleRate, channels);
        impl_->sampleRate = sampleRate;
        impl_->channels = channels;
    }
    impl_->stopRequested.store(false);
    impl_->paused.store(false);
    impl_->playedSamples.store(0);
    impl_->mixRate.store(0);
    impl_->mixChannels.store(0);
    impl_->running.store(true);
    impl_->worker = std::thread(RenderThread, impl_.get());
    return true;
}

} // namespace earthvo
