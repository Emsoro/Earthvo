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

namespace {

std::vector<float> ConvertForMixFormat(const std::vector<float>& pcm, int sampleRate,
                                       int channels, int targetRate, int targetChannels) {
    std::vector<float> data = pcm;
    if (sampleRate != targetRate) data = ResampleLinear(data, sampleRate, targetRate);
    if (channels == targetChannels || data.empty()) return data;

    const size_t frames = data.size() / static_cast<size_t>(channels);
    std::vector<float> converted;
    converted.reserve(frames * static_cast<size_t>(targetChannels));
    for (size_t frame = 0; frame < frames; ++frame) {
        const float mono = data[frame * static_cast<size_t>(channels)];
        for (int channel = 0; channel < targetChannels; ++channel)
            converted.push_back(mono);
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
        size_t position = 0;
        size_t tailFrames = 0;
        const size_t total = impl->source.size();

        BYTE* initial = nullptr;
        hr = render->GetBuffer(bufferFrames, &initial);
        if (FAILED(hr)) break;
        std::memset(initial, 0, static_cast<size_t>(bufferFrames) * mixChannels *
                                (mixFloat ? sizeof(float) : sizeof(int16_t)));
        render->ReleaseBuffer(bufferFrames, 0);
        client->Start();

        using namespace std::chrono_literals;
        while (!impl->stopRequested.load()) {
            UINT32 padding = 0;
            if (FAILED(client->GetCurrentPadding(&padding))) break;
            const UINT32 available = bufferFrames > padding ? bufferFrames - padding : 0;
            if (available == 0) {
                std::this_thread::sleep_for(5ms);
                continue;
            }

            BYTE* data = nullptr;
            hr = render->GetBuffer(available, &data);
            if (FAILED(hr)) break;

            const size_t frames = available;
            const size_t channels = static_cast<size_t>(mixChannels);
            const size_t needed = frames * channels;
            const size_t remaining = total > position ? total - position : 0;
            const size_t playedHere = std::min(frames, remaining);
            const size_t tailHere = frames - playedHere;
            if (mixFloat) {
                auto* output = reinterpret_cast<float*>(data);
                for (size_t i = 0; i < needed; ++i) {
                    if (!impl->paused.load() && position < total)
                        output[i] = impl->source[position++];
                    else
                        output[i] = 0.0f;
                }
            } else {
                auto* output = reinterpret_cast<int16_t*>(data);
                for (size_t i = 0; i < needed; ++i) {
                    float value = 0.0f;
                    if (!impl->paused.load() && position < total)
                        value = impl->source[position++];
                    const int16_t sample = value >= 0.0f
                        ? static_cast<int16_t>(value * 32767.0f)
                        : static_cast<int16_t>(value * 32768.0f);
                    output[i] = sample;
                }
            }
            render->ReleaseBuffer(available, 0);

            if (!impl->paused.load()) tailFrames += tailHere;
            if (tailFrames >= static_cast<size_t>(bufferFrames) * 2) break;
            std::this_thread::sleep_for(10ms);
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
        impl_->source = pcm;
        impl_->sampleRate = sampleRate;
        impl_->channels = channels;
    }
    impl_->stopRequested.store(false);
    impl_->paused.store(false);
    impl_->running.store(true);
    impl_->worker = std::thread(RenderThread, impl_.get());
    return true;
}

} // namespace earthvo
