// SPDX-License-Identifier: MIT
#include "ModelPaths.h"

#include "Utf8.h"

#include <windows.h>

#include <vector>

namespace earthvo {

std::wstring JoinPath(const std::wstring& left, const std::wstring& right) {
    if (left.empty()) return right;
    if (right.empty()) return left;
    const wchar_t last = left.back();
    if (last == L'\\' || last == L'/') return left + right;
    return left + L'\\' + right;
}

namespace {

std::wstring EnvironmentVariable(const wchar_t* name) {
    DWORD needed = GetEnvironmentVariableW(name, nullptr, 0);
    if (needed == 0) return {};
    std::wstring value(needed, L'\0');
    GetEnvironmentVariableW(name, value.data(), needed);
    if (!value.empty() && value.back() == L'\0') value.pop_back();
    return value;
}

bool IsDirectory(const std::wstring& path) {
    const DWORD attributes = GetFileAttributesW(path.c_str());
    return attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_DIRECTORY);
}

} // namespace

ModelPaths ResolveModelPaths() {
    ModelPaths paths;

    std::vector<std::wstring> candidates;
    const std::wstring fromEnvironment = EnvironmentVariable(L"EARTHVO_MODEL_ROOT");
    if (!fromEnvironment.empty()) candidates.push_back(fromEnvironment);
    candidates.push_back(JoinPath(ExeDirectory(), L"models"));

    wchar_t workingDirectory[MAX_PATH] = {};
    if (GetCurrentDirectoryW(MAX_PATH, workingDirectory) != 0) {
        candidates.push_back(JoinPath(workingDirectory, L"models"));
    }
#if defined(EARTHVO_DEV_MODEL_ROOT)
    candidates.push_back(EARTHVO_DEV_MODEL_ROOT);
#endif

    for (const auto& candidate : candidates) {
        if (IsDirectory(candidate)) {
            paths.root = candidate;
            break;
        }
    }

    if (paths.root.empty()) paths.root = candidates.empty() ? L"models" : candidates.front();

    paths.kokoroRoot = JoinPath(JoinPath(paths.root, L"kokoro"), L"Kokoro-82M-v1.0-ONNX");
    paths.kokoroModel = JoinPath(JoinPath(paths.kokoroRoot, L"onnx"), L"model_quantized.onnx");
    paths.kokoroTokenizer = JoinPath(paths.kokoroRoot, L"tokenizer.json");
    paths.kokoroVoices = JoinPath(paths.kokoroRoot, L"voices");

    paths.mossTtsRoot = JoinPath(JoinPath(paths.root, L"moss"), L"MOSS-TTS-Nano-100M-ONNX");
    paths.mossCodecRoot = JoinPath(JoinPath(paths.root, L"moss"), L"MOSS-Audio-Tokenizer-Nano-ONNX");
    paths.mossManifest = JoinPath(paths.mossTtsRoot, L"browser_poc_manifest.json");
    paths.mossTtsMeta = JoinPath(paths.mossTtsRoot, L"tts_browser_onnx_meta.json");
    paths.mossCodecMeta = JoinPath(paths.mossCodecRoot, L"codec_browser_onnx_meta.json");
    paths.mossVocab = JoinPath(paths.root, L"moss_spm_vocab.tsv");
    if (!FileExists(paths.mossVocab)) {
        paths.mossVocab = JoinPath(ExeDirectory(), L"moss_spm_vocab.tsv");
    }

    const std::wstring envData = EnvironmentVariable(L"EARTHVO_ESPEAK_DATA");
    if (!envData.empty() && IsDirectory(envData)) {
        paths.espeakData = envData;
    } else {
        paths.espeakData = JoinPath(ExeDirectory(), L"espeak-ng-data");
    }
    return paths;
}

} // namespace earthvo
