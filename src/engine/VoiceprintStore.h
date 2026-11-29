// SPDX-License-Identifier: MIT
#pragma once

#include "TtsTypes.h"

#include <memory>
#include <string>
#include <vector>

namespace earthvo {

// UI-thread-owned store for cloned voice profiles. Persistence is a small JSON
// file next to the executable by default; EARTHVO_VOICEPRINT_STORE overrides it.
class VoiceprintStore final {
public:
    explicit VoiceprintStore(std::wstring path = {});

    const std::wstring& Path() const { return path_; }
    const std::vector<VoiceprintProfile>& All() const { return profiles_; }
    const VoiceprintProfile* Find(const std::string& id) const;

    bool Load(std::string* error = nullptr);
    bool Save(std::string* error = nullptr) const;
    bool Add(const VoiceprintProfile& profile, std::string* error = nullptr);

private:
    std::wstring path_;
    std::vector<VoiceprintProfile> profiles_;
};

} // namespace earthvo
