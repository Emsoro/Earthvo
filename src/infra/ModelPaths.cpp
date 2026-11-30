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

void EnableModelDllSearch() {
    const std::wstring models = JoinPath(ExeDirectory(), L"models");
    SetDllDirectoryW(models.c_str());
    // Explicitly preload ORT from models: imported DLLs are otherwise resolved
    // from the executable directory first, which defeats a clean models-only
    // deployment.
    LoadLibraryW(JoinPath(models, L"onnxruntime.dll").c_str());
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

    // Models are runtime assets: they live next to the executable. The working
    // directory and the source tree are deliberately NOT searched -- a release
    // build must never accidentally load models from the project folder.
    std::vector<std::wstring> candidates;
    const std::wstring fromEnvironment = EnvironmentVariable(L"EARTHVO_MODEL_ROOT");
    if (!fromEnvironment.empty()) candidates.push_back(fromEnvironment);
    candidates.push_back(JoinPath(ExeDirectory(), L"models"));

    for (const auto& candidate : candidates) {
        if (IsDirectory(candidate)) {
            paths.root = candidate;
            break;
        }
    }

    if (paths.root.empty()) paths.root = candidates.empty() ? L"models" : candidates.front();

    paths.kokoroRoot = JoinPath(JoinPath(paths.root, L"kokoro"), L"Kokoro-82M-v1.1-zh-ONNX-fp16");
    const std::wstring kokoroOverride = EnvironmentVariable(L"EARTHVO_KOKORO_MODEL_ROOT");
    if (!kokoroOverride.empty()) {
        paths.kokoroRoot = IsDirectory(kokoroOverride) ? kokoroOverride
                                                       : JoinPath(paths.root, kokoroOverride);
    }
    const std::wstring kokoroFile = EnvironmentVariable(L"EARTHVO_KOKORO_MODEL_FILE");
    paths.kokoroModel = JoinPath(paths.kokoroRoot,
                                 kokoroFile.empty() ? L"onnx/model_fp16.onnx" : kokoroFile);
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
        const std::wstring inModels = JoinPath(paths.root, L"espeak-ng-data");
        paths.espeakData = IsDirectory(inModels) ? inModels
                                                 : JoinPath(ExeDirectory(), L"espeak-ng-data");
    }
    return paths;
}

} // namespace earthvo
