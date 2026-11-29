// SPDX-License-Identifier: MIT
#pragma once

#include <string>

namespace earthvo {

struct ModelPaths {
    std::wstring root;
    std::wstring kokoroRoot;
    std::wstring kokoroModel;
    std::wstring kokoroTokenizer;
    std::wstring kokoroVoices;
    std::wstring espeakData;
    std::wstring mossTtsRoot;
    std::wstring mossCodecRoot;
    std::wstring mossManifest;
    std::wstring mossTtsMeta;
    std::wstring mossCodecMeta;
    std::wstring mossVocab;
};

// Resolution order for the model root:
//   1. EARTHVO_MODEL_ROOT environment variable
//   2. <exe directory>\models
//   3. <working directory>\models
// The last one keeps developer builds working from the repository root.
ModelPaths ResolveModelPaths();

// Add <exe>/models to the DLL search path before ORT/espeak are loaded.
void EnableModelDllSearch();

std::wstring JoinPath(const std::wstring& left, const std::wstring& right);

} // namespace earthvo
