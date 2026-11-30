// SPDX-License-Identifier: MIT
#pragma once

#include <memory>
#include <string>
#include <vector>

namespace earthvo {

class WasapiPlayer final {
public:
    WasapiPlayer();
    ~WasapiPlayer();

    // Plays float interleaved PCM on the WASAPI shared-mode render endpoint.
    // Conversion to the device mix format (sample rate / channel count / float
    // or PCM16) happens inside the playback thread.
    bool Play(const std::vector<float>& pcm, int sampleRate, int channels,
              std::string* error = nullptr);
    void Pause();
    void Resume();
    void Stop();
    bool IsPlaying() const;
    size_t PlayedSamples() const;
    // Playback position in seconds, measured in the device mix format. Use this
    // for UI progress; PlayedSamples() is in converted interleaved samples.
    double PlaybackSeconds() const;

    struct Impl; // exposed only so the render thread can take a raw pointer

private:
    std::unique_ptr<Impl> impl_;
};

} // namespace earthvo
