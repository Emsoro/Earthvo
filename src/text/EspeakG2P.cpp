// SPDX-License-Identifier: MIT
#include "EspeakG2P.h"

#include "ModelPaths.h"
#include "Utf8.h"

#include <windows.h>

#include <filesystem>
#include <vector>

#ifdef EARTHVO_ESPEAK_STATIC
#include <espeak-ng/speak_lib.h>
#endif

namespace earthvo {
namespace {

template <typename T>
T LoadFunction(void* library, const char* name) {
    return reinterpret_cast<T>(GetProcAddress(static_cast<HMODULE>(library), name));
}

#ifndef EARTHVO_ESPEAK_STATIC
std::vector<std::string> LibraryCandidates() {
    std::vector<std::string> candidates;
    DWORD needed = GetEnvironmentVariableW(L"EARTHVO_ESPEAK_DLL", nullptr, 0);
    if (needed > 0) {
        std::wstring value(needed, L'\0');
        GetEnvironmentVariableW(L"EARTHVO_ESPEAK_DLL", value.data(), needed);
        if (!value.empty() && value.back() == L'\0') value.pop_back();
        candidates.push_back(WideToUtf8(value));
    }

    const std::wstring exe = ExeDirectory();
    candidates.push_back(WideToUtf8(JoinPath(ResolveModelPaths().root, L"espeak-ng.dll")));
    candidates.push_back(WideToUtf8(JoinPath(exe, L"espeak-ng.dll")));
    candidates.push_back("espeak-ng.dll"); // PATH
    candidates.push_back("C:\\Program Files\\Calibre2\\app\\bin\\piper\\espeak-ng.dll");
    return candidates;
}

bool IsDirectoryUtf8(const std::string& path) {
    if (path.empty()) return false;
    const DWORD attributes = GetFileAttributesW(Utf8ToWide(path).c_str());
    return attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_DIRECTORY);
}
#endif

} // namespace

EspeakG2P::~EspeakG2P() { Shutdown(); }

bool EspeakG2P::Initialize(const std::string& dataPathUtf8, std::string* error) {
    if (ready_) return true;

#ifdef EARTHVO_ESPEAK_STATIC
    initialize_ = +[](int, int options, const char* path, int) {
        return static_cast<int>(
            espeak_Initialize(AUDIO_OUTPUT_RETRIEVAL, options, path, 0));
    };
    setVoiceByName_ = +[](const char* name) {
        return static_cast<int>(espeak_SetVoiceByName(name));
    };
    textToPhonemes_ = +[](const void** text, int textmode, int phonememode) {
        return espeak_TextToPhonemes(text, textmode, phonememode);
    };
    terminate_ = +[] { espeak_Terminate(); };
    std::error_code ignored;
    const bool directory = !dataPathUtf8.empty() &&
                           std::filesystem::is_directory(
                               std::filesystem::path(Utf8ToWide(dataPathUtf8)), ignored);
    const char* dataPath = directory ? dataPathUtf8.c_str() : nullptr;
#else
    for (const auto& candidate : LibraryCandidates()) {
        library_ = LoadLibraryA(candidate.c_str());
        if (library_ != nullptr) break;
    }
    if (library_ == nullptr) {
        if (error) *error = "未找到 espeak-ng.dll";
        return false;
    }

    initialize_ = LoadFunction<int (*)(int, int, const char*, int)>(library_, "espeak_Initialize");
    setVoiceByName_ = LoadFunction<int (*)(const char*)>(library_, "espeak_SetVoiceByName");
    textToPhonemes_ = LoadFunction<const char* (*)(const void**, int, int)>(
        library_, "espeak_TextToPhonemes");
    terminate_ = LoadFunction<void (*)()>(library_, "espeak_Terminate");
    if (!initialize_ || !setVoiceByName_ || !textToPhonemes_) {
        if (error) *error = "espeak-ng.dll 缺少所需导出函数";
        FreeLibrary(static_cast<HMODULE>(library_));
        library_ = nullptr;
        return false;
    }
    const char* dataPath = IsDirectoryUtf8(dataPathUtf8) ? dataPathUtf8.c_str() : nullptr;
#endif

    // espeakAUDIO_OUTPUT_RETRIEVAL = 1: no audio device is opened.
    const int sampleRate = initialize_(1, 0, dataPath, 0);
    if (sampleRate <= 0) {
        if (error) *error = "espeak-ng 初始化失败";
#ifndef EARTHVO_ESPEAK_STATIC
        FreeLibrary(static_cast<HMODULE>(library_));
        library_ = nullptr;
#endif
        return false;
    }
    if (setVoiceByName_("en-us") != 0) {
        if (error) *error = "无法设置 espeak-ng 英文音色";
        if (terminate_) terminate_();
#ifndef EARTHVO_ESPEAK_STATIC
        FreeLibrary(static_cast<HMODULE>(library_));
        library_ = nullptr;
#endif
        return false;
    }
    ready_ = true;
    return true;
}

std::string EspeakG2P::Phonemize(const std::string& utf8Text, std::string* error) {
    if (!ready_ || utf8Text.empty()) {
        if (error && !ready_) *error = "espeak-ng 未初始化";
        return {};
    }
    std::string input = utf8Text;
    input.push_back('\0');
    const void* pointer = input.data();
    const char* result = textToPhonemes_(&pointer, 0, 2); // mode 0 = 8-bit UTF-8, phonemes = IPA
    if (result == nullptr) {
        if (error) *error = "espeak-ng 音素转换失败";
        return {};
    }
    return result;
}

void EspeakG2P::Shutdown() {
    if (terminate_ && ready_) terminate_();
#ifndef EARTHVO_ESPEAK_STATIC
    if (library_ != nullptr) FreeLibrary(static_cast<HMODULE>(library_));
    library_ = nullptr;
#endif
    initialize_ = nullptr;
    setVoiceByName_ = nullptr;
    textToPhonemes_ = nullptr;
    terminate_ = nullptr;
    ready_ = false;
}

} // namespace earthvo
