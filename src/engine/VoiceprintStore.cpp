// SPDX-License-Identifier: MIT
#include "VoiceprintStore.h"

#include "Json.h"
#include "ModelPaths.h"
#include "Utf8.h"

#include <windows.h>

#include <algorithm>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <sstream>

namespace earthvo {
namespace {

std::wstring ResolveStorePath() {
    const DWORD needed = GetEnvironmentVariableW(L"EARTHVO_VOICEPRINT_STORE", nullptr, 0);
    if (needed > 0) {
        std::wstring value(needed, L'\0');
        GetEnvironmentVariableW(L"EARTHVO_VOICEPRINT_STORE", value.data(), needed);
        if (!value.empty() && value.back() == L'\0') value.pop_back();
        if (!value.empty()) return value;
    }
    const std::wstring directory = JoinPath(ExeDirectory(), L"voiceprints");
    const std::wstring store = JoinPath(directory, L"voiceprints.json");
    // Migrate the old exe-root store without deleting user data.
    const std::wstring legacy = JoinPath(ExeDirectory(), L"voiceprints.json");
    if (!FileExists(store) && FileExists(legacy)) {
        CreateDirectoryW(directory.c_str(), nullptr);
        CopyFileW(legacy.c_str(), store.c_str(), TRUE);
    }
    return store;
}

void EnsureParentDirectory(const std::wstring& path) {
    size_t separator = path.find_first_of(L"\\/");
    while (separator != std::wstring::npos) {
        const std::wstring directory = path.substr(0, separator);
        if (separator > 1 && !directory.empty() && directory.back() != L':') {
            CreateDirectoryW(directory.c_str(), nullptr);
        }
        separator = path.find_first_of(L"\\/", separator + 1);
    }
}

std::string JsonString(const std::string& value) {
    std::string out;
    out.push_back('"');
    for (unsigned char ch : value) {
        switch (ch) {
        case '"': out += "\\\""; break;
        case '\\': out += "\\\\"; break;
        case '\n': out += "\\n"; break;
        case '\r': out += "\\r"; break;
        case '\t': out += "\\t"; break;
        default:
            if (ch < 0x20) {
                char buffer[8] = {};
                std::snprintf(buffer, sizeof(buffer), "\\u%04x", ch);
                out += buffer;
            } else {
                out.push_back(static_cast<char>(ch));
            }
            break;
        }
    }
    out.push_back('"');
    return out;
}

std::string JsonString(const std::shared_ptr<Json>& node, const char* key) {
    if (!node) return {};
    const auto value = node->Get(key);
    return value ? value->AsString() : std::string();
}

int JsonInt(const std::shared_ptr<Json>& node, const char* key, int fallback = 0) {
    if (!node) return fallback;
    const auto value = node->Get(key);
    return value && value->GetType() == Json::Type::Number ? value->AsInt() : fallback;
}

double JsonNumber(const std::shared_ptr<Json>& node, const char* key, double fallback = 0.0) {
    if (!node) return fallback;
    const auto value = node->Get(key);
    return value && value->GetType() == Json::Type::Number ? value->AsNumber() : fallback;
}

bool JsonBool(const std::shared_ptr<Json>& node, const char* key, bool fallback = false) {
    if (!node) return fallback;
    const auto value = node->Get(key);
    return value && value->GetType() == Json::Type::Bool ? value->AsBool() : fallback;
}

bool Fail(std::string* error, const char* message) {
    if (error) *error = message;
    return false;
}

} // namespace

VoiceprintStore::VoiceprintStore(std::wstring path) : path_(std::move(path)) {
    if (path_.empty()) path_ = ResolveStorePath();
}

const VoiceprintProfile* VoiceprintStore::Find(const std::string& id) const {
    if (id.empty()) return nullptr;
    const auto found = std::find_if(profiles_.begin(), profiles_.end(),
                                    [&](const VoiceprintProfile& p) { return p.id == id; });
    return found == profiles_.end() ? nullptr : &*found;
}

bool VoiceprintStore::Load(std::string* error) {
    std::ifstream file(path_, std::ios::binary);
    if (!file) return true; // first run: no store file yet
    const std::string text((std::istreambuf_iterator<char>(file)),
                           std::istreambuf_iterator<char>());
    if (text.empty()) return true;

    std::string parseError;
    const auto root = Json::Parse(text, &parseError);
    if (!root) return Fail(error, ("声纹库解析失败：" + parseError).c_str());
    const auto list = root->Get("voiceprints");
    if (!list || !list->IsArray()) return Fail(error, "声纹库缺少 voiceprints 数组");

    profiles_.clear();
    for (const auto& row : list->AsArray()) {
        VoiceprintProfile profile;
        profile.id = JsonString(row, "id");
        if (profile.id.empty()) continue;
        profile.name = JsonString(row, "name");
        profile.sourcePath = JsonString(row, "sourcePath");
        profile.durationSeconds = JsonNumber(row, "durationSeconds");
        profile.sampleRate = JsonInt(row, "sampleRate", 48000);
        profile.channels = JsonInt(row, "channels", 2);
        profile.promptFrameCount = JsonInt(row, "promptFrameCount");
        profile.numQuantizers = JsonInt(row, "numQuantizers", 16);
        profile.consent = JsonBool(row, "consent");

        const auto codes = row->Get("promptCodes");
        if (codes && codes->IsArray()) {
            for (const auto& frame : codes->AsArray())
                profile.promptCodes.push_back(frame->AsIntArray());
        }
        if (!profile.promptCodes.empty()) profiles_.push_back(std::move(profile));
    }
    return true;
}

bool VoiceprintStore::Save(std::string* error) const {
    std::ostringstream out;
    out << "{\n  \"version\": 1,\n  \"voiceprints\": [";
    for (size_t i = 0; i < profiles_.size(); ++i) {
        const auto& profile = profiles_[i];
        out << (i == 0 ? "\n" : ",\n") << "    {\n";
        out << "      \"id\": " << JsonString(profile.id) << ",\n";
        out << "      \"name\": " << JsonString(profile.name) << ",\n";
        out << "      \"sourcePath\": " << JsonString(profile.sourcePath) << ",\n";
        out << "      \"durationSeconds\": " << std::to_string(profile.durationSeconds) << ",\n";
        out << "      \"sampleRate\": " << profile.sampleRate << ",\n";
        out << "      \"channels\": " << profile.channels << ",\n";
        out << "      \"promptFrameCount\": " << profile.promptFrameCount << ",\n";
        out << "      \"numQuantizers\": " << profile.numQuantizers << ",\n";
        out << "      \"consent\": " << (profile.consent ? "true" : "false") << ",\n";
        out << "      \"promptCodes\": [";
        for (size_t frame = 0; frame < profile.promptCodes.size(); ++frame) {
            out << (frame == 0 ? "\n" : ",\n") << "        [";
            for (size_t code = 0; code < profile.promptCodes[frame].size(); ++code) {
                if (code != 0) out << ", ";
                out << profile.promptCodes[frame][code];
            }
            out << "]";
        }
        out << (profile.promptCodes.empty() ? "" : "\n      ") << "]\n";
        out << "    }";
    }
    out << (profiles_.empty() ? "" : "\n  ") << "]\n}\n";

    EnsureParentDirectory(path_);
    std::ofstream file(path_, std::ios::binary | std::ios::trunc);
    if (!file) return Fail(error, "无法写入声纹库文件");
    file << out.str();
    if (!file) return Fail(error, "声纹库写入失败");
    return true;
}

bool VoiceprintStore::Add(const VoiceprintProfile& profile, std::string* error) {
    if (profile.id.empty()) return Fail(error, "声纹缺少 ID");
    if (profile.promptCodes.empty()) return Fail(error, "声纹缺少 prompt codes");

    const auto previous = profiles_;
    const auto found = std::find_if(profiles_.begin(), profiles_.end(),
                                    [&](const VoiceprintProfile& p) { return p.id == profile.id; });
    if (found == profiles_.end()) {
        profiles_.push_back(profile);
    } else {
        *found = profile;
    }
    if (!Save(error)) {
        profiles_ = previous;
        return false;
    }
    return true;
}

} // namespace earthvo
