// SPDX-License-Identifier: MIT
#include "AacEncoder.h"

#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <objbase.h>
#include <wrl/client.h>

#include <algorithm>
#include <cstdio>
#include <cstring>

#pragma comment(lib, "mfplat.lib")
#pragma comment(lib, "mfreadwrite.lib")
#pragma comment(lib, "mfuuid.lib")

namespace earthvo {
namespace {

bool Hr(HRESULT hr, const char* what, std::string* error) {
    if (SUCCEEDED(hr)) return true;
    char code[32] = {};
    std::snprintf(code, sizeof(code), "0x%08lX", static_cast<unsigned long>(hr));
    if (error) *error = std::string(what) + " (HRESULT " + code + ")";
    return false;
}

} // namespace

struct AacEncoder::Impl {
    Microsoft::WRL::ComPtr<IMFSinkWriter> writer;
    DWORD streamIndex = 0;
    int sampleRate = 48000;
    int channels = 2;
    LONGLONG sampleTime = 0;
    bool writing = false;
    bool finalized = false;
    bool startedMf = false;
    bool comInitialized = false;
};

AacEncoder::AacEncoder() : impl_(std::make_unique<Impl>()) {}

AacEncoder::~AacEncoder() {
    if (!impl_ || !impl_->writing || impl_->finalized) return;
    impl_->writer->Finalize();
    if (impl_->startedMf) MFShutdown();
    if (impl_->comInitialized) CoUninitialize();
}

bool AacEncoder::Initialize(const std::wstring& path, int sampleRate, int channels,
                            int bitrateKbps, std::string* error) {
    if (!impl_ || impl_->writing) return Hr(E_INVALIDARG, "AAC 编码器已初始化", error);
    if (sampleRate <= 0 || channels <= 0) return Hr(E_INVALIDARG, "AAC 采样参数无效", error);

    const HRESULT com = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    if (SUCCEEDED(com)) {
        impl_->comInitialized = true;
    } else if (com != RPC_E_CHANGED_MODE) {
        return Hr(com, "COM 初始化失败", error);
    }

    HRESULT hr = MFStartup(MF_VERSION, MFSTARTUP_NOSOCKET);
    if (!Hr(hr, "MFStartup 失败", error)) return false;
    impl_->startedMf = true;

    Microsoft::WRL::ComPtr<IMFMediaType> input;
    hr = MFCreateMediaType(&input);
    if (!Hr(hr, "创建 AAC 输入类型失败", error)) return false;
    input->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Audio);
    input->SetGUID(MF_MT_SUBTYPE, MFAudioFormat_PCM);
    input->SetUINT32(MF_MT_AUDIO_NUM_CHANNELS, static_cast<UINT32>(channels));
    input->SetUINT32(MF_MT_AUDIO_SAMPLES_PER_SECOND, static_cast<UINT32>(sampleRate));
    input->SetUINT32(MF_MT_AUDIO_BLOCK_ALIGNMENT, static_cast<UINT32>(channels * 2));
    input->SetUINT32(MF_MT_AUDIO_AVG_BYTES_PER_SECOND,
                     static_cast<UINT32>(sampleRate * channels * 2));
    input->SetUINT32(MF_MT_AUDIO_BITS_PER_SAMPLE, 16);
    input->SetUINT32(MF_MT_ALL_SAMPLES_INDEPENDENT, TRUE);

    Microsoft::WRL::ComPtr<IMFMediaType> output;
    hr = MFCreateMediaType(&output);
    if (!Hr(hr, "创建 AAC 输出类型失败", error)) return false;
    output->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Audio);
    output->SetGUID(MF_MT_SUBTYPE, MFAudioFormat_AAC);
    output->SetUINT32(MF_MT_AUDIO_NUM_CHANNELS, static_cast<UINT32>(channels));
    output->SetUINT32(MF_MT_AUDIO_SAMPLES_PER_SECOND, static_cast<UINT32>(sampleRate));
    output->SetUINT32(MF_MT_AUDIO_AVG_BYTES_PER_SECOND,
                     static_cast<UINT32>(std::max(8000, bitrateKbps * 1000 / 8)));
    output->SetUINT32(MF_MT_AUDIO_BITS_PER_SAMPLE, 16);

    hr = MFCreateSinkWriterFromURL(path.c_str(), nullptr, nullptr, &impl_->writer);
    if (!Hr(hr, "创建 AAC 写出器失败", error)) return false;
    hr = impl_->writer->AddStream(output.Get(), &impl_->streamIndex);
    if (!Hr(hr, "AAC AddStream 失败", error)) return false;
    hr = impl_->writer->SetInputMediaType(impl_->streamIndex, input.Get(), nullptr);
    if (!Hr(hr, "AAC SetInputMediaType 失败", error)) return false;
    hr = impl_->writer->BeginWriting();
    if (!Hr(hr, "AAC BeginWriting 失败", error)) return false;

    impl_->sampleRate = sampleRate;
    impl_->channels = channels;
    impl_->sampleTime = 0;
    impl_->writing = true;
    return true;
}

bool AacEncoder::EncodePcm16(const std::vector<int16_t>& pcm, std::string* error) {
    if (!impl_ || !impl_->writing || impl_->finalized)
        return Hr(E_INVALIDARG, "AAC 编码器未初始化", error);
    if (pcm.empty()) return true;

    const UINT32 bytes = static_cast<UINT32>(pcm.size() * sizeof(int16_t));
    Microsoft::WRL::ComPtr<IMFMediaBuffer> buffer;
    HRESULT hr = MFCreateMemoryBuffer(bytes, &buffer);
    if (!Hr(hr, "创建 AAC 缓冲失败", error)) return false;
    BYTE* destination = nullptr;
    hr = buffer->Lock(&destination, nullptr, nullptr);
    if (!Hr(hr, "锁定 AAC 缓冲失败", error)) return false;
    std::memcpy(destination, pcm.data(), bytes);
    buffer->Unlock();
    buffer->SetCurrentLength(bytes);

    Microsoft::WRL::ComPtr<IMFSample> sample;
    hr = MFCreateSample(&sample);
    if (!Hr(hr, "创建 AAC 样本失败", error)) return false;
    hr = sample->AddBuffer(buffer.Get());
    if (!Hr(hr, "AAC AddBuffer 失败", error)) return false;
    const LONGLONG frames = static_cast<LONGLONG>(pcm.size() / static_cast<size_t>(impl_->channels));
    const LONGLONG duration = frames * 10000000 / impl_->sampleRate;
    sample->SetSampleTime(impl_->sampleTime);
    sample->SetSampleDuration(duration);
    impl_->sampleTime += duration;
    hr = impl_->writer->WriteSample(impl_->streamIndex, sample.Get());
    return Hr(hr, "AAC WriteSample 失败", error);
}

bool AacEncoder::Finalize(std::string* error) {
    if (!impl_ || !impl_->writing || impl_->finalized) return true;
    HRESULT hr = impl_->writer->Finalize();
    if (!Hr(hr, "AAC Finalize 失败", error)) return false;
    impl_->finalized = true;
    impl_->writing = false;
    if (impl_->startedMf) {
        MFShutdown();
        impl_->startedMf = false;
    }
    if (impl_->comInitialized) {
        CoUninitialize();
        impl_->comInitialized = false;
    }
    return true;
}

} // namespace earthvo
