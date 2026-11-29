// SPDX-License-Identifier: MIT
#pragma once

#include <string>

namespace earthvo {

// Dynamically loads espeak-ng.dll; no import library is needed. IPA is
// obtained through espeak_TextToPhonemes (phoneme mode 2), which matches
// the Kokoro phoneme alphabet closely enough for a prototype.
class EspeakG2P final {
public:
    ~EspeakG2P();

    bool Initialize(const std::string& dataPathUtf8, std::string* error = nullptr);
    bool Ready() const { return ready_; }

    // Returns an IPA string (UTF-8). Call only from the inference thread.
    std::string Phonemize(const std::string& utf8Text, std::string* error = nullptr);

    void Shutdown();

private:
    void* library_ = nullptr;
    int (*initialize_)(int, int, const char*, int) = nullptr;
    int (*setVoiceByName_)(const char*) = nullptr;
    const char* (*textToPhonemes_)(const void**, int, int) = nullptr;
    void (*terminate_)() = nullptr;
    bool ready_ = false;
};

} // namespace earthvo
