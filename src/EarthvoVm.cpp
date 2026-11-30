#include "EarthvoVm.h"

#include "Core.h"
#include "Widget.h"
#include "AacEncoder.h"
#include "Examples.h"
#include "KokoroEngine.h"
#include "MossEngine.h"
#include "Resampler.h"
#include "Utf8.h"
#include "WavWriter.h"

#include <windows.h>
#include <shellapi.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cwchar>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iterator>
#include <random>

namespace app {

namespace {

class PropertyCallback final : public wui::IPropertyObserver {
public:
    explicit PropertyCallback(std::function<void(const wui::Value&)> fn) : fn_(std::move(fn)) {}
    void OnSourceChanged(const wui::Value& value) override { fn_(value); }

private:
    std::function<void(const wui::Value&)> fn_;
};

wui::Color Color(float r, float g, float b, float a = 1.0f) {
    wui::Color c;
    c.r = r;
    c.g = g;
    c.b = b;
    c.a = a;
    c.token = wui::Token::None;
    return c;
}

std::wstring FileNameFromPath(const std::wstring& path) {
    const size_t slash = path.find_last_of(L"\\/");
    return slash == std::wstring::npos ? path : path.substr(slash + 1);
}

std::wstring FormatClock(double seconds) {
    const int whole = std::max(0, static_cast<int>(seconds));
    wchar_t buffer[32] = {};
    swprintf(buffer, 32, L"%02d:%02d", whole / 60, whole % 60);
    return buffer;
}

std::wstring SanitizeFileName(const std::wstring& input) {
    std::wstring result;
    result.reserve(input.size());
    for (wchar_t ch : input) {
        const bool invalid = ch == L'\\' || ch == L'/' || ch == L':' || ch == L'*' ||
                             ch == L'?' || ch == L'"' || ch == L'<' || ch == L'>' ||
                             ch == L'|' || ch == L' ';
        result.push_back(invalid ? L'_' : ch);
    }
    return result.empty() ? L"voice" : result;
}

std::wstring TimestampCompact() {
    const std::time_t now = std::time(nullptr);
    std::tm local{};
    localtime_s(&local, &now);
    wchar_t buffer[32] = {};
    swprintf(buffer, 32, L"%04d%02d%02d_%02d%02d%02d", local.tm_year + 1900,
             local.tm_mon + 1, local.tm_mday, local.tm_hour, local.tm_min, local.tm_sec);
    return buffer;
}

std::wstring PickExample(const wchar_t* const* items, size_t count, int& lastIndex) {
    if (count == 0) return {};
    static std::random_device seed;
    static std::mt19937 rng(seed());
    size_t index = std::uniform_int_distribution<size_t>(0, count - 1)(rng);
    if (count > 1 && index == static_cast<size_t>(lastIndex)) {
        index = (index + 1) % count;
    }
    lastIndex = static_cast<int>(index);
    return items[index];
}

std::vector<std::wstring> KokoroVoiceIds() {
    const earthvo::ModelPaths paths = earthvo::ResolveModelPaths();
    std::vector<std::wstring> ids;
    std::error_code ignored;
    for (std::filesystem::directory_iterator it(paths.kokoroVoices, ignored), end;
         it != end; it.increment(ignored)) {
        if (!it->is_regular_file(ignored)) continue;
        if (it->path().extension().wstring() != L".bin") continue;
        ids.push_back(it->path().stem().wstring());
    }
    std::sort(ids.begin(), ids.end());
    if (ids.empty()) {
        ids = {L"af_heart", L"af_bella", L"am_adam", L"bf_alice", L"bm_george"};
    }
    return ids;
}

std::wstring VoiceMetaFromId(const std::wstring& id) {
    if (id.rfind(L"af_", 0) == 0) return L"英文 · US · Female · " + id;
    if (id.rfind(L"am_", 0) == 0) return L"英文 · US · Male · " + id;
    if (id.rfind(L"bf_", 0) == 0) return L"英文 · UK · Female · " + id;
    if (id.rfind(L"bm_", 0) == 0) return L"英文 · UK · Male · " + id;
    if (id.rfind(L"zf_", 0) == 0) return L"中文 · Female · " + id;
    if (id.rfind(L"zm_", 0) == 0) return L"中文 · Male · " + id;
    return id;
}

std::wstring ShortVoiceName(const std::wstring& id) {
    const size_t underscore = id.find(L'_');
    const std::wstring shortName = underscore == std::wstring::npos ? id : id.substr(underscore + 1);
    return shortName.empty() ? id : shortName;
}

std::wstring AvatarPathFor(const std::wstring& engine, bool female, int index) {
    static const int kokoroFemale[] = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17};
    static const int kokoroMale[] = {18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31, 32};
    static const int mossFemale[] = {33, 34, 35, 36, 37, 38, 39};
    static const int mossMale[] = {40, 41, 42};

    const bool kokoro = engine == L"Kokoro";
    const int* ids = kokoro ? (female ? kokoroFemale : kokoroMale)
                            : (female ? mossFemale : mossMale);
    const size_t count = kokoro ? (female ? 17u : 15u) : (female ? 7u : 3u);
    const size_t slot = (static_cast<size_t>(std::max(1, index)) - 1) % count;
    return L"res:svg/" + std::to_wstring(ids[slot]);
}

int AvatarIndexForId(const std::wstring& id) {
    size_t hash = 1469598103934665603ull;
    for (wchar_t ch : id) {
        hash ^= static_cast<size_t>(ch);
        hash *= 1099511628211ull;
    }
    return static_cast<int>(hash % 1000) + 1;
}

std::wstring MossVoiceDisplayName(const std::string& id) {
    static const std::map<std::string, std::wstring> names = {
        {"Junhao", L"俊豪"}, {"Xiaoyu", L"小雨"}, {"Zhiming", L"志明"},
        {"Weiguo", L"卫国"}, {"Yuewen", L"悦文"}, {"Lingyu", L"灵雨"},
        {"Trump", L"Trump"}, {"Ava", L"Ava"}, {"Bella", L"Bella"},
        {"Adam", L"Adam"}, {"Nathan", L"Nathan"}, {"Soyo", L"Soyo"},
        {"Saki", L"Saki"}, {"Mortis", L"Mortis"}, {"Umiri", L"Umiri"},
        {"Mei", L"Mei"}, {"Anon", L"Anon"}, {"Arisa", L"Arisa"},
    };
    const auto it = names.find(id);
    return it == names.end() ? earthvo::Utf8ToWide(id) : it->second;
}

struct MossVoiceInfo {
    std::string id;
    std::wstring display;
    std::wstring group;
};

std::vector<MossVoiceInfo> MossBuiltinVoices() {
    const std::vector<MossVoiceInfo> fallback = {
        {"Xiaoyu", L"小雨", L"Chinese Female"},
        {"Junhao", L"俊豪", L"Chinese Male"}};
    const earthvo::ModelPaths paths = earthvo::ResolveModelPaths();
    std::ifstream file(paths.mossManifest, std::ios::binary);
    if (!file) return fallback;
    const std::string text{std::istreambuf_iterator<char>(file),
                           std::istreambuf_iterator<char>()};
    std::string error;
    const auto manifest = earthvo::Json::Parse(text, &error);
    if (!manifest) return fallback;
    const auto builtin = manifest->Get("builtin_voices");
    if (!builtin || !builtin->IsArray()) return fallback;
    std::vector<MossVoiceInfo> result;
    for (const auto& row : builtin->AsArray()) {
        const auto voice = row->Get("voice");
        if (!voice) continue;
        const std::string id = voice->AsString();
        if (id.empty()) continue;
        const auto group = row->Get("group");
        result.push_back({id, MossVoiceDisplayName(id),
                          group ? earthvo::Utf8ToWide(group->AsString()) : L"MOSS Voice"});
    }
    return result.empty() ? fallback : result;
}

std::wstring ResolveSampleDirectory() {
#if defined(EARTHVO_SAMPLE_DIR)
    const std::wstring path = EARTHVO_SAMPLE_DIR;
#else
    const std::wstring path = earthvo::JoinPath(earthvo::ExeDirectory(), L"sample");
#endif
    std::error_code ignored;
    std::filesystem::create_directories(std::filesystem::path(path), ignored);
    return path;
}

std::wstring ResolveOutputDirectory() {
    char* override = nullptr;
    size_t overrideLength = 0;
    std::wstring path;
    if (_dupenv_s(&override, &overrideLength, "EARTHVO_OUTPUT_DIR") == 0 &&
        override != nullptr && overrideLength > 1) {
        path = earthvo::Utf8ToWide(override);
    } else {
        path = earthvo::JoinPath(earthvo::ExeDirectory(), L"outputs");
    }
    std::free(override);
    std::error_code ignored;
    std::filesystem::create_directories(std::filesystem::path(path), ignored);
    return path;
}

std::vector<float> To48kStereo(const earthvo::TtsChunk& audio) {
    if (audio.sampleRate <= 0 || audio.channels <= 0 || audio.pcm.empty()) return {};
    if (audio.sampleRate == 48000 && audio.channels == 2) return audio.pcm;

    std::vector<std::vector<float>> channels(
        static_cast<size_t>(audio.channels), std::vector<float>(audio.pcm.size() / audio.channels));
    for (size_t frame = 0; frame < channels[0].size(); ++frame) {
        for (int channel = 0; channel < audio.channels; ++channel) {
            channels[static_cast<size_t>(channel)][frame] =
                audio.pcm[frame * static_cast<size_t>(audio.channels) +
                          static_cast<size_t>(channel)];
        }
    }
    for (auto& channel : channels)
        channel = earthvo::ResampleLinear(channel, audio.sampleRate, 48000);
    if (channels.empty()) return {};

    std::vector<float> result;
    result.reserve(channels[0].size() * 2);
    for (size_t frame = 0; frame < channels[0].size(); ++frame) {
        result.push_back(channels[0][frame]);
        result.push_back(channels.size() == 1 ? channels[0][frame] : channels[1][frame]);
    }
    return result;
}

std::vector<int16_t> ToPcm16(const std::vector<float>& pcm) {
    std::vector<int16_t> result;
    result.reserve(pcm.size());
    for (float sample : pcm) {
        const float clamped = std::clamp(sample, -1.0f, 1.0f);
        result.push_back(static_cast<int16_t>(clamped < 0 ? clamped * 32768.0f
                                                          : clamped * 32767.0f));
    }
    return result;
}

std::wstring VoiceprintMetaText(const earthvo::VoiceprintProfile& profile) {
    wchar_t buffer[96] = {};
    swprintf(buffer, 96, L"%.1fs · %d Hz · %d 帧 · 已授权",
             profile.durationSeconds, profile.sampleRate, profile.promptFrameCount);
    return buffer;
}

} // namespace

EarthvoVm::EarthvoVm() {
    GenerateCommandValue.Set(std::make_shared<wui::RelayCommand>([this] { OnGenerate(); }));
    CancelCommandValue.Set(std::make_shared<wui::RelayCommand>([this] { OnCancel(); }));
    PlayCommandValue.Set(std::make_shared<wui::RelayCommand>([this] { OnPlay(); }));
    PauseCommandValue.Set(std::make_shared<wui::RelayCommand>([this] { OnPause(); }));
    StopCommandValue.Set(std::make_shared<wui::RelayCommand>([this] { OnStop(); }));
    ExportCommandValue.Set(std::make_shared<wui::RelayCommand>([this] { OnExport(); }));
    OpenOutputFolderCommandValue.Set(
        std::make_shared<wui::RelayCommand>([this] { OnOpenOutputFolder(); }));
    MossCommandValue.Set(std::make_shared<wui::RelayCommand>([this] { OnMoss(); }));
    KokoroCommandValue.Set(std::make_shared<wui::RelayCommand>([this] { OnKokoro(); }));
    WavCommandValue.Set(std::make_shared<wui::RelayCommand>([this] { OnWav(); }));
    AacCommandValue.Set(std::make_shared<wui::RelayCommand>([this] { OnAac(); }));
    VoiceprintCommandValue.Set(std::make_shared<wui::RelayCommand>([this] { OnVoiceprint(); }));
    PickAudioCommandValue.Set(std::make_shared<wui::RelayCommand>([this] { OnPickAudio(); }));
    AnalyzeCommandValue.Set(std::make_shared<wui::RelayCommand>([this] { OnAnalyze(); }));
    SaveVoiceprintCommandValue.Set(std::make_shared<wui::RelayCommand>([this] { OnSaveVoiceprint(); }));
    CloseVoiceprintCommandValue.Set(std::make_shared<wui::RelayCommand>([this] { OnCloseVoiceprint(); }));
    DemoCommandValue.Set(std::make_shared<wui::RelayCommand>([this] { OnDemo(); }));
    ChineseExampleCommandValue.Set(
        std::make_shared<wui::RelayCommand>([this] { OnChineseExample(); }));
    EnglishExampleCommandValue.Set(
        std::make_shared<wui::RelayCommand>([this] { OnEnglishExample(); }));
    ClearTextCommandValue.Set(std::make_shared<wui::RelayCommand>([this] { OnClearText(); }));

    Voices.Set(std::make_shared<wui::ObservableList<VoiceRow>>());
    History.Set(std::make_shared<wui::ObservableList<HistoryRow>>());
    Voiceprints.Set(std::make_shared<wui::ObservableList<VoiceprintRow>>());

    Make("Text", Text);
    Make("CharCount", CharCount);
    Make("Status", Status);
    Make("EngineHint", EngineHint);
    Make("EngineStat", EngineStat);
    Make("SampleRate", SampleRate);
    Make("WaveTime", WaveTime);
    Make("RtfText", RtfText);
    Make("ProgressText", ProgressText);
    Make("ProgressPercent", ProgressPercent);
    Make("PlaybackPercent", PlaybackPercent);
    Make("Speed", Speed);
    Make("SpeedText", SpeedText);
    Make("VoiceIndex", VoiceIndex);
    Make("MossTabBackground", MossTabBackground);
    Make("MossTabForeground", MossTabForeground);
    Make("KokoroTabBackground", KokoroTabBackground);
    Make("KokoroTabForeground", KokoroTabForeground);
    Make("WavTabBackground", WavTabBackground);
    Make("WavTabForeground", WavTabForeground);
    Make("AacTabBackground", AacTabBackground);
    Make("AacTabForeground", AacTabForeground);
    Make("CanGenerate", CanGenerate);
    Make("CanCancel", CanCancel);
    Make("CanAnalyze", CanAnalyze);
    Make("CanSaveVoiceprint", CanSaveVoiceprint);
    Make("VoiceprintOpen", VoiceprintOpen);
    Make("CanUseVoiceprint", CanUseVoiceprint);
    Make("CanChangeSpeed", CanChangeSpeed);
    Make("ExportButtonText", ExportButtonText);
    Make("TransportHint", TransportHint);
    Make("OutputPathText", OutputPathText);
    Make("OutputPath", OutputPath);
    Make("VoiceprintName", VoiceprintName);
    Make("VoiceFileText", VoiceFileText);
    Make("VoiceNameInput", VoiceNameInput);
    Make("AnalyzeButtonText", AnalyzeButtonText);
    Make("ConsentChecked", ConsentChecked);
    Make("Waveform", Waveform);
    Make("Voices", Voices);
    Make("History", History);
    Make("Voiceprints", Voiceprints);
    Make("GenerateCommand", GenerateCommandValue);
    Make("CancelCommand", CancelCommandValue);
    Make("PlayCommand", PlayCommandValue);
    Make("PauseCommand", PauseCommandValue);
    Make("StopCommand", StopCommandValue);
    Make("ExportCommand", ExportCommandValue);
    Make("OpenOutputFolderCommand", OpenOutputFolderCommandValue);
    Make("MossCommand", MossCommandValue);
    Make("KokoroCommand", KokoroCommandValue);
    Make("WavCommand", WavCommandValue);
    Make("AacCommand", AacCommandValue);
    Make("VoiceprintCommand", VoiceprintCommandValue);
    Make("PickAudioCommand", PickAudioCommandValue);
    Make("AnalyzeCommand", AnalyzeCommandValue);
    Make("SaveVoiceprintCommand", SaveVoiceprintCommandValue);
    Make("CloseVoiceprintCommand", CloseVoiceprintCommandValue);
    Make("DemoCommand", DemoCommandValue);
    Make("ChineseExampleCommand", ChineseExampleCommandValue);
    Make("EnglishExampleCommand", EnglishExampleCommandValue);
    Make("ClearTextCommand", ClearTextCommandValue);

    auto watch = [this](auto& property, auto handler) {
        auto callback = std::make_unique<PropertyCallback>(std::move(handler));
        property.Subscribe(callback.get());
        observers_.push_back(std::move(callback));
    };
    watch(Text, [this](const wui::Value&) { UpdateCharCount(); });
    watch(Speed, [this](const wui::Value&) { UpdateSpeedText(); });
    watch(ConsentChecked, [this](const wui::Value&) {
        CanSaveVoiceprint.Set(analyzed_ && ConsentChecked.Get());
    });
    watch(VoiceIndex, [this](const wui::Value&) {
        if (settingVoiceIndex_) return;
        UpdateVoiceSelection();
        Status.Set(L"音色已切换");
    });

    ttsEngine_ = std::make_shared<earthvo::KokoroEngine>();
    mossEngine_ = std::make_shared<earthvo::MossEngine>();
    voiceprintStore_ = std::make_shared<earthvo::VoiceprintStore>();
    std::string storeError;
    voiceprintStore_->Load(&storeError);
    mossEngine_->SetVoiceprintStore(voiceprintStore_);

    jobs_ = std::make_shared<earthvo::TtsJobManager>();
    jobs_->Start();
    player_ = std::make_unique<earthvo::WasapiPlayer>();

    ResetWaveform();
    RefreshVoiceprints();
    SetEngine("moss");
    SetExportFormat("wav");
    UpdateCharCount();
    UpdateSpeedText();
}

void EarthvoVm::UpdateCharCount() {
    CharCount.Set(std::to_wstring(Text.Get().size()) + L" 字");
}

void EarthvoVm::UpdateSpeedText() {
    wchar_t buffer[32] = {};
    swprintf(buffer, 32, L"%.2fx", Speed.Get());
    SpeedText.Set(buffer);
}

void EarthvoVm::UpdateVoiceSelection() {
    auto list = std::static_pointer_cast<wui::ObservableList<VoiceRow>>(Voices.Get());
    if (!list) return;
    const int index = static_cast<int>(VoiceIndex.Get());
    if (index < 0 || static_cast<size_t>(index) >= list->Count()) return;
    const auto row = list->At(static_cast<size_t>(index));
    voiceName_ = row->Id.Get().empty() ? earthvo::WideToUtf8(row->Name.Get())
                                       : earthvo::WideToUtf8(row->Id.Get());
}

std::wstring EarthvoVm::CurrentVoiceLabel() const {
    auto list = std::static_pointer_cast<wui::ObservableList<VoiceRow>>(Voices.Get());
    if (list) {
        const int index = static_cast<int>(VoiceIndex.Get());
        if (index >= 0 && static_cast<size_t>(index) < list->Count()) {
            const std::wstring name = list->At(static_cast<size_t>(index))->Name.Get();
            if (!name.empty()) return name;
        }
    }
    return earthvo::Utf8ToWide(voiceName_);
}

std::wstring EarthvoVm::OutputFileBase() const {
    return SanitizeFileName(earthvo::Utf8ToWide(engine_)) + L"_" +
           SanitizeFileName(CurrentVoiceLabel()) + L"_" + TimestampCompact();
}

bool EarthvoVm::DrainBackendEvents() {
    if (!jobs_) return false;
    const auto events = jobs_->Drain();
    if (events.empty()) return false;
    for (const auto& event : events) {
        if (event.type == earthvo::TtsEvent::Type::Progress) {
            progress_ = static_cast<float>(event.percent);
            UpdateProgress();
            if (auto stream = std::dynamic_pointer_cast<wui::ChartStream>(Waveform.Get())) {
                wavePhase_ += 0.21f;
                stream->Push(std::sin(wavePhase_) * 0.42f +
                             std::sin(wavePhase_ * 0.37f) * 0.18f);
            }
            continue;
        }

        if (event.type == earthvo::TtsEvent::Type::AnalyzeProgress) {
            AnalyzeButtonText.Set(std::to_wstring(event.percent) + L"%");
            continue;
        }

        if (event.type == earthvo::TtsEvent::Type::AnalyzeDone) {
            analyzing_ = false;
            analyzed_ = true;
            pendingProfile_ = event.profile;
            AnalyzeButtonText.Set(L"分析完成");
            CanSaveVoiceprint.Set(ConsentChecked.Get());
            VoiceFileText.Set(FileNameFromPath(earthvo::Utf8ToWide(pendingProfile_.sourcePath)) +
                              L" · " + VoiceprintMetaText(pendingProfile_));
            Status.Set(L"参考音频分析完成");
            continue;
        }

        if (event.type == earthvo::TtsEvent::Type::AnalyzeError) {
            analyzing_ = false;
            analyzed_ = false;
            pendingProfile_ = {};
            AnalyzeButtonText.Set(L"重新分析");
            VoiceFileText.Set(L"分析失败：" + earthvo::Utf8ToWide(event.error));
            CanAnalyze.Set(!pickedAudioPath_.empty());
            CanSaveVoiceprint.Set(false);
            Status.Set(L"声纹分析失败");
            continue;
        }

        busy_ = false;
        CanGenerate.Set(true);
        CanCancel.Set(false);
        if (event.type == earthvo::TtsEvent::Type::Error) {
            progress_ = 0.0f;
            UpdateProgress();
            Status.Set(earthvo::Utf8ToWide(event.error));
            TransportHint.Set(L"合成未完成");
            continue;
        }

        progress_ = 100.0f;
        UpdateProgress();
        lastResult_ = event.result;
        audioReady_ = lastResult_.ok && !lastResult_.audio.pcm.empty();
        Status.Set(L"模型就绪");
        TransportHint.Set(L"可播放最新音频");
        const double seconds = static_cast<double>(lastResult_.audio.pcm.size()) /
                               static_cast<double>(std::max(1, lastResult_.audio.sampleRate *
                                                               lastResult_.audio.channels));
        const int whole = static_cast<int>(seconds);
        wchar_t duration[32] = {};
        swprintf(duration, 32, L"%02d:%02d", whole / 60, whole % 60);
        WaveTime.Set(duration);
        RtfText.Set(std::to_wstring(lastResult_.rtf).substr(0, 4));

        const std::wstring generated = earthvo::JoinPath(
            ResolveOutputDirectory(), OutputFileBase() + L".wav");
        std::string saveError;
        if (earthvo::WriteWavPcm16(generated, lastResult_.audio.pcm,
                                   lastResult_.audio.sampleRate, lastResult_.audio.channels,
                                   &saveError)) {
            OutputPath.Set(generated);
            OutputPathText.Set(L"已生成：" + generated);
        } else {
            OutputPath.Set(L"");
            OutputPathText.Set(L"生成成功 · 自动保存失败：" + earthvo::Utf8ToWide(saveError));
        }

        if (auto stream = std::dynamic_pointer_cast<wui::ChartStream>(Waveform.Get())) {
            const size_t total = lastResult_.audio.pcm.size();
            const size_t points = std::min<size_t>(160, total);
            for (size_t i = 0; i < points; ++i) {
                const size_t index = total == 0 ? 0 : i * total / points;
                stream->Push(lastResult_.audio.pcm[index]);
            }
            while (static_cast<int>(stream->Count()) < 160) stream->Push(0.0f);
        }

        const auto voiceIt = voiceprintStore_ ? voiceprintStore_->Find(voiceName_) : nullptr;
        const std::wstring voiceLabel = voiceIt
            ? earthvo::Utf8ToWide(voiceIt->name)
            : earthvo::Utf8ToWide(voiceName_);
        AddHistory(Text.Get(), voiceLabel, duration);
    }
    return true;
}

void EarthvoVm::RefreshTabColors() {
    const wui::Color white = Color(1.0f, 1.0f, 1.0f);
    const wui::Color clear = Color(1.0f, 1.0f, 1.0f, 0.0f);
    const wui::Color wine = Color(0.557f, 0.106f, 0.322f);
    const wui::Color muted = Color(0.549f, 0.451f, 0.573f);

    MossTabBackground.Set(engine_ == "moss" ? wine : clear);
    MossTabForeground.Set(engine_ == "moss" ? white : muted);
    KokoroTabBackground.Set(engine_ == "kokoro" ? wine : clear);
    KokoroTabForeground.Set(engine_ == "kokoro" ? white : muted);
    WavTabBackground.Set(exportFormat_ == "wav" ? wine : clear);
    WavTabForeground.Set(exportFormat_ == "wav" ? white : muted);
    AacTabBackground.Set(exportFormat_ == "aac" ? wine : clear);
    AacTabForeground.Set(exportFormat_ == "aac" ? white : muted);
}

void EarthvoVm::RefreshVoices() {
    auto list = std::static_pointer_cast<wui::ObservableList<VoiceRow>>(Voices.Get());
    if (!list) return;
    list->Clear();

    if (engine_ == "moss") {
        const auto builtins = MossBuiltinVoices();
        for (size_t i = 0; i < builtins.size(); ++i) {
            auto row = std::make_shared<VoiceRow>();
            const std::wstring display = builtins[i].display;
            row->Name.Set(display);
            row->Meta.Set(builtins[i].group);
            row->Tag.Set(L"中文");
            row->Id.Set(earthvo::Utf8ToWide(builtins[i].id));
            row->Initial.Set(display.empty() ? L"声" : display.substr(0, 1));
            const bool female = builtins[i].group.find(L"Female") != std::wstring::npos;
            row->Avatar.Set(AvatarPathFor(L"MOSS", female, static_cast<int>(i) + 1));
            list->Add(row);
        }

        if (voiceprintStore_) {
            for (const auto& profile : voiceprintStore_->All()) {
                auto row = std::make_shared<VoiceRow>();
                const std::wstring displayName = earthvo::Utf8ToWide(profile.name);
                row->Name.Set(displayName);
                row->Meta.Set(VoiceprintMetaText(profile));
                row->Tag.Set(L"克隆");
                row->Id.Set(earthvo::Utf8ToWide(profile.id));
                row->Initial.Set(displayName.empty() ? L"克" : displayName.substr(0, 1));
                const int avatarSeed = AvatarIndexForId(earthvo::Utf8ToWide(profile.id));
                row->Avatar.Set(AvatarPathFor(L"MOSS", avatarSeed % 2 == 0, avatarSeed));
                list->Add(row);
            }
        }
        if (list->Count() == builtins.size()) {
            auto placeholder = std::make_shared<VoiceRow>();
            placeholder->Name.Set(L"参考音频克隆");
            placeholder->Meta.Set(L"请先在声纹库添加 3–10 秒参考音频");
            placeholder->Tag.Set(L"克隆");
            placeholder->Initial.Set(L"克");
            placeholder->Avatar.Set(AvatarPathFor(L"MOSS", false, 1));
            list->Add(placeholder);
        }
    } else {
        const auto ids = KokoroVoiceIds();
        const auto kokoroPaths = earthvo::ResolveModelPaths();
        const bool showChineseVoices =
            kokoroPaths.kokoroRoot.find(L"v1.1") != std::wstring::npos;
        for (size_t i = 0; i < ids.size(); ++i) {
            // v1.0's zf_/zm_ styles do not match its tokenizer, so keep them out
            // of the v1.0 list. v1.1-zh has a matching tokenizer and is shown
            // for A/B comparison.
            const bool chineseVoice = ids[i].rfind(L"zf_", 0) == 0 ||
                                      ids[i].rfind(L"zm_", 0) == 0;
            if (!showChineseVoices && chineseVoice) continue;
            auto row = std::make_shared<VoiceRow>();
            const std::wstring display = ShortVoiceName(ids[i]);
            row->Name.Set(display);
            row->Meta.Set(VoiceMetaFromId(ids[i]));
            row->Tag.Set(chineseVoice ? L"中文" : L"英文");
            row->Id.Set(ids[i]);
            row->Initial.Set(display.empty() ? L"?" : display.substr(0, 1));
            const bool female = ids[i].rfind(L"af_", 0) == 0 ||
                                ids[i].rfind(L"bf_", 0) == 0 ||
                                ids[i].rfind(L"zf_", 0) == 0;
            row->Avatar.Set(AvatarPathFor(L"Kokoro", female, static_cast<int>(i) + 1));
            list->Add(row);
        }
    }
}

void EarthvoVm::RefreshVoiceprints() {
    auto list = std::static_pointer_cast<wui::ObservableList<VoiceprintRow>>(Voiceprints.Get());
    if (!list) return;
    list->Clear();
    activeVoiceprint_.reset();

    if (voiceprintStore_) {
        for (const auto& profile : voiceprintStore_->All()) {
            auto row = std::make_shared<VoiceprintRow>();
            row->Name.Set(earthvo::Utf8ToWide(profile.name));
            row->Meta.Set(VoiceprintMetaText(profile));
            row->Id.Set(earthvo::Utf8ToWide(profile.id));
            const int avatarSeed = AvatarIndexForId(earthvo::Utf8ToWide(profile.id));
            row->Avatar.Set(AvatarPathFor(L"MOSS", avatarSeed % 2 == 0, avatarSeed));
            row->UseText.Set(profile.id == activeVoiceprintId_ ? L"使用中" : L"选用");
            if (profile.id == activeVoiceprintId_) activeVoiceprint_ = row;
            list->Add(row);
        }
    }

    const size_t count = voiceprintStore_ ? voiceprintStore_->All().size() : 0;
    VoiceprintName.Set(count == 0 ? L"未添加克隆声纹"
                                  : L"声纹库 · " + std::to_wstring(count) + L" 个克隆");
}

void EarthvoVm::SetEngine(const std::string& engine) {
    engine_ = engine;
    const bool moss = engine == "moss";
    EngineHint.Set(moss ? L"中文 / 多语言" : L"仅英文");
    EngineStat.Set(moss ? L"MOSS" : L"Kokoro");
    SampleRate.Set(moss ? L"48 kHz · Stereo" : L"24 kHz · Mono");
    CanUseVoiceprint.Set(moss);
    CanChangeSpeed.Set(!moss);
    RefreshVoices();
    settingVoiceIndex_ = true;
    VoiceIndex.Set(0.0);
    settingVoiceIndex_ = false;
    UpdateVoiceSelection();
    RefreshTabColors();
}

void EarthvoVm::SetExportFormat(const std::string& format) {
    exportFormat_ = format;
    const bool wav = format == "wav";
    ExportButtonText.Set(wav ? L"导出 WAV" : L"导出 AAC");
    TransportHint.Set(wav ? L"无损导出" : L"有损压缩 · 192 kbps");
    RefreshTabColors();
}

void EarthvoVm::ResetWaveform() {
    auto stream = std::make_shared<wui::ChartStream>(160);
    std::vector<wui::ChartPoint> seed;
    seed.reserve(160);
    for (size_t i = 0; i < 160; ++i) {
        const double y = std::sin(static_cast<double>(i) * 0.19) * 0.28 +
                         std::sin(static_cast<double>(i) * 0.043) * 0.12;
        seed.push_back(wui::ChartPoint{static_cast<double>(i), y});
    }
    stream->PushPoints(std::move(seed));
    Waveform.Set(std::static_pointer_cast<wui::RefObject>(stream));
    waveIndex_ = 160;
    wavePhase_ = 0.0f;
}

void EarthvoVm::UpdateProgress() {
    ProgressPercent.Set(progress_);
    ProgressText.Set(progress_ <= 0 ? L"READY" : progress_ >= 100 ? L"DONE" :
                     std::to_wstring(static_cast<int>(progress_)) + L"%");
}

void EarthvoVm::AddHistory(const std::wstring& text, const std::wstring& voice,
                           const std::wstring& duration) {
    auto list = std::static_pointer_cast<wui::ObservableList<HistoryRow>>(History.Get());
    if (!list) return;
    auto row = std::make_shared<HistoryRow>();
    row->Text.Set(text);
    row->Meta.Set(EngineStat.Get() + L" · " + voice);
    row->Duration.Set(duration);
    list->Add(row);
    while (list->Count() > 5) list->RemoveAt(0);
}

bool EarthvoVm::Tick(float dt) {
    bool changed = false;

    changed = DrainBackendEvents();

    const double secondsPerSample =
        1.0 / static_cast<double>(std::max(1, lastResult_.audio.sampleRate *
                                          std::max(1, lastResult_.audio.channels)));
    const double totalSeconds =
        static_cast<double>(lastResult_.audio.pcm.size()) * secondsPerSample;

    if (playing_ && player_ && !player_->IsPlaying()) {
        playing_ = false;
        PlaybackPercent.Set(100.0);
        WaveTime.Set(FormatClock(totalSeconds) + L" / " + FormatClock(totalSeconds));
        Status.Set(L"模型就绪");
        TransportHint.Set(L"播放结束");
        changed = true;
    }

    if (playing_ && player_) {
        const double playedSeconds = player_->PlaybackSeconds();
        PlaybackPercent.Set(totalSeconds > 0.0
                                ? std::clamp(playedSeconds / totalSeconds * 100.0, 0.0, 100.0)
                                : 0.0);
        WaveTime.Set(FormatClock(playedSeconds) + L" / " + FormatClock(totalSeconds));
        changed = true;
    }

    // The waveform is a snapshot of the generated audio. Do not feed synthetic
    // points into ChartStream while playing: the extra per-frame property change
    // forces a full repaint and was audible as startup crackle on slower machines.

    if (busy_ && progress_ < 95.0f) {
        // Long ONNX inference emits few backend progress events. Advance a
        // bounded visual estimate so the bar and hero badge never look frozen.
        progress_ = std::min(95.0f, progress_ + dt * 18.0f);
        UpdateProgress();
        changed = true;
    }
    return changed;
}

void EarthvoVm::OnGenerate() {
    if (busy_) return;
    const std::wstring text = Text.Get();
    if (text.empty()) {
        Status.Set(L"请先输入文本");
        return;
    }
    auto* engine = engine_ == "moss" ? mossEngine_.get() : ttsEngine_.get();
    if (!engine || !jobs_) {
        Status.Set(L"合成引擎不可用");
        return;
    }

    UpdateVoiceSelection();
    busy_ = true;
    playing_ = false;
    audioReady_ = false;
    progress_ = 0.0f;
    Status.Set(L"生成中…");
    TransportHint.Set(L"合成中");
    CanGenerate.Set(false);
    CanCancel.Set(true);
    ResetWaveform();
    UpdateProgress();
    cancel_ = jobs_->Generate(*engine, text, voiceName_, static_cast<float>(Speed.Get()));
}

void EarthvoVm::OnCancel() {
    if (!busy_) return;
    if (cancel_) cancel_->store(true);
    busy_ = false;
    progress_ = 0.0f;
    Status.Set(L"已取消");
    TransportHint.Set(L"生成已取消");
    CanGenerate.Set(true);
    CanCancel.Set(false);
    UpdateProgress();
}

void EarthvoVm::OnPlay() {
    if (!audioReady_ || !player_) {
        Status.Set(L"请先生成音频");
        return;
    }
    std::string error;
    if (!player_->Play(lastResult_.audio.pcm, lastResult_.audio.sampleRate,
                       lastResult_.audio.channels, &error)) {
        Status.Set(L"播放失败：" + earthvo::Utf8ToWide(error));
        return;
    }
    playing_ = true;
    PlaybackPercent.Set(0.0);
    const double totalSeconds =
        static_cast<double>(lastResult_.audio.pcm.size()) /
        static_cast<double>(std::max(1, lastResult_.audio.sampleRate *
                                     std::max(1, lastResult_.audio.channels)));
    WaveTime.Set(L"00:00 / " + FormatClock(totalSeconds));
    Status.Set(L"播放中…");
    TransportHint.Set(L"播放中");
}

void EarthvoVm::OnPause() {
    if (player_) player_->Pause();
    playing_ = false;
    Status.Set(L"已暂停");
    TransportHint.Set(L"播放已暂停");
}

void EarthvoVm::OnStop() {
    if (player_) player_->Stop();
    playing_ = false;
    PlaybackPercent.Set(0.0);
    WaveTime.Set(L"00:00 / " + FormatClock(
        static_cast<double>(lastResult_.audio.pcm.size()) /
        static_cast<double>(std::max(1, lastResult_.audio.sampleRate *
                                     std::max(1, lastResult_.audio.channels)))));
    Status.Set(L"模型就绪");
    TransportHint.Set(L"播放已停止");
}

void EarthvoVm::OnExport() {
    if (!audioReady_) {
        Status.Set(L"请先生成音频");
        return;
    }
    const bool aac = exportFormat_ == "aac";
    const std::wstring extension = aac ? L".m4a" : L".wav";
    const std::wstring base = OutputFileBase();
    std::wstring path;

    if (dialogs_) {
        wui::FileDialogRequest request;
        request.title = aac ? L"导出 AAC" : L"导出 WAV";
        request.defaultExtension = aac ? L"m4a" : L"wav";
        request.suggestedName = base + extension;
        request.initialPath = ResolveOutputDirectory();
        request.filters = aac ? std::vector<wui::FileFilter>{{L"AAC 音频", L"*.m4a"}}
                              : std::vector<wui::FileFilter>{{L"WAV 音频", L"*.wav"}};
        const auto result = dialogs_->ShowSave(request);
        if (result.accepted && !result.paths.empty()) path = result.paths.front();
    }

    // A dialog that fails or is unavailable must not make the export button look
    // dead. Fall back to a timestamped file in outputs/.
    if (path.empty()) {
        path = earthvo::JoinPath(ResolveOutputDirectory(), base + extension);
    }

    std::string error;
    if (aac) {
        const std::vector<float> pcm48 = To48kStereo(lastResult_.audio);
        if (pcm48.empty()) {
            Status.Set(L"AAC 导出失败：音频采样参数无效");
            return;
        }
        earthvo::AacEncoder encoder;
        if (!encoder.Initialize(path, 48000, 2, 192, &error)) {
            Status.Set(L"AAC 导出失败：" + earthvo::Utf8ToWide(error));
            return;
        }
        if (!encoder.EncodePcm16(ToPcm16(pcm48), &error) ||
            !encoder.Finalize(&error)) {
            Status.Set(L"AAC 导出失败：" + earthvo::Utf8ToWide(error));
            return;
        }
        Status.Set(L"AAC 已导出");
        TransportHint.Set(L"AAC 已导出 · 可试听");
    } else {
        if (!earthvo::WriteWavPcm16(path, lastResult_.audio.pcm,
                                    lastResult_.audio.sampleRate,
                                    lastResult_.audio.channels, &error)) {
            Status.Set(L"导出失败：" + earthvo::Utf8ToWide(error));
            return;
        }
        Status.Set(L"WAV 已导出");
        TransportHint.Set(L"WAV 已导出 · 可试听");
    }
    OutputPath.Set(path);
    OutputPathText.Set(L"已导出：" + path);
}

void EarthvoVm::OnOpenOutputFolder() {
    std::wstring folder = OutputPath.Get().empty()
                              ? ResolveOutputDirectory()
                              : std::filesystem::path(OutputPath.Get()).parent_path().wstring();
    if (folder.empty()) folder = ResolveOutputDirectory();
    std::error_code ignored;
    std::filesystem::create_directories(std::filesystem::path(folder), ignored);
    ShellExecuteW(GetActiveWindow(), L"open", folder.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
}

void EarthvoVm::OnMoss() { SetEngine("moss"); }
void EarthvoVm::OnKokoro() { SetEngine("kokoro"); }
void EarthvoVm::OnWav() { SetExportFormat("wav"); }
void EarthvoVm::OnAac() { SetExportFormat("aac"); }

void EarthvoVm::OnVoiceprint() {
    if (engine_ == "moss") VoiceprintOpen.Set(true);
}

void EarthvoVm::OnCloseVoiceprint() { VoiceprintOpen.Set(false); }

void EarthvoVm::OnPickAudio() {
    if (!dialogs_) {
        Status.Set(L"文件对话框不可用（自检模式）");
        return;
    }
    wui::FileDialogRequest request;
    request.title = L"选择参考音频（3–10 秒 WAV）";
    request.defaultExtension = L"wav";
    request.filters = {{L"WAV 音频", L"*.wav"}, {L"所有文件", L"*.*"}};
    const auto result = dialogs_->ShowOpen(request);
    if (!result.accepted || result.paths.empty()) return;
    pickedAudioPath_ = result.paths.front();
    analyzed_ = false;
    analyzing_ = false;
    pendingProfile_ = {};
    VoiceFileText.Set(FileNameFromPath(pickedAudioPath_) + L" · 等待分析");
    AnalyzeButtonText.Set(L"分析音频");
    CanAnalyze.Set(true);
    CanSaveVoiceprint.Set(false);
}

void EarthvoVm::OnAnalyze() {
    if (pickedAudioPath_.empty()) {
        Status.Set(L"请先选择参考音频");
        return;
    }
    if (!ConsentChecked.Get()) {
        Status.Set(L"请先确认声音使用权");
        VoiceFileText.Set(L"请先勾选授权声明");
        return;
    }
    if (!mossEngine_ || !jobs_) {
        Status.Set(L"声纹分析引擎不可用");
        return;
    }
    analyzing_ = true;
    analyzed_ = false;
    pendingProfile_ = {};
    CanAnalyze.Set(false);
    CanSaveVoiceprint.Set(false);
    AnalyzeButtonText.Set(L"0%");
    VoiceFileText.Set(L"分析中：" + FileNameFromPath(pickedAudioPath_));

    std::string name = earthvo::WideToUtf8(VoiceNameInput.Get());
    if (name.empty()) name = earthvo::WideToUtf8(FileNameFromPath(pickedAudioPath_));
    jobs_->AnalyzeVoiceprint(*mossEngine_, pickedAudioPath_, name, ConsentChecked.Get());
}

void EarthvoVm::OnSaveVoiceprint() {
    if (!analyzed_ || pendingProfile_.promptCodes.empty()) {
        Status.Set(L"请先分析参考音频");
        return;
    }
    if (!ConsentChecked.Get()) {
        Status.Set(L"请先确认声音使用权");
        return;
    }
    if (!voiceprintStore_) {
        Status.Set(L"声纹库不可用");
        return;
    }

    std::wstring name = VoiceNameInput.Get();
    if (name.empty()) name = FileNameFromPath(earthvo::Utf8ToWide(pendingProfile_.sourcePath)) + L" 声纹";
    pendingProfile_.name = earthvo::WideToUtf8(name);
    pendingProfile_.consent = true;

    std::string error;
    if (!voiceprintStore_->Add(pendingProfile_, &error)) {
        Status.Set(L"声纹保存失败：" + earthvo::Utf8ToWide(error));
        return;
    }

    activeVoiceprintId_ = pendingProfile_.id;
    RefreshVoiceprints();
    RefreshVoices();
    auto voiceList = std::static_pointer_cast<wui::ObservableList<VoiceRow>>(Voices.Get());
    if (voiceList) {
        for (size_t i = 0; i < voiceList->Count(); ++i) {
            if (voiceList->At(i)->Id.Get() == earthvo::Utf8ToWide(activeVoiceprintId_)) {
                settingVoiceIndex_ = true;
                VoiceIndex.Set(static_cast<double>(i));
                settingVoiceIndex_ = false;
                UpdateVoiceSelection();
                break;
            }
        }
    }
    VoiceprintName.Set(name);
    VoiceprintOpen.Set(false);
    pickedAudioPath_.clear();
    analyzed_ = false;
    pendingProfile_ = {};
    VoiceFileText.Set(L"拖入或点击选择参考音频");
    VoiceNameInput.Set(L"");
    ConsentChecked.Set(false);
    AnalyzeButtonText.Set(L"分析音频");
    CanAnalyze.Set(false);
    CanSaveVoiceprint.Set(false);
    Status.Set(L"声纹已保存并启用");
}

void EarthvoVm::OnDemo() {
    const bool moss = engine_ == "moss";
    AddHistory(moss ? L"会议将在五分钟后开始。" : L"The meeting will start in five minutes.", L"演示音色", L"00:03");
    AddHistory(moss ? L"请提前准备好你的问题。" : L"Please prepare your questions in advance.", L"演示音色", L"00:03");
    AddHistory(moss ? L"感谢大家今天的参与。" : L"Thanks everyone for joining today.", L"演示音色", L"00:03");
    WaveTime.Set(L"00:09");
}

void EarthvoVm::OnChineseExample() {
    static int lastIndex = -1;
    const std::wstring sample = PickExample(earthvo::examples::Chinese,
                                            earthvo::examples::ChineseCount, lastIndex);
    if (sample.empty()) return;
    Text.Set(sample);
    Status.Set(L"已载入中文示例");
}

void EarthvoVm::OnEnglishExample() {
    static int lastIndex = -1;
    const std::wstring sample = PickExample(earthvo::examples::English,
                                            earthvo::examples::EnglishCount, lastIndex);
    if (sample.empty()) return;
    Text.Set(sample);
    Status.Set(L"已载入英文示例");
}

void EarthvoVm::OnClearText() {
    Text.Set(L"");
}

} // namespace app
