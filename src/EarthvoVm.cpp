#include "EarthvoVm.h"

#include "Core.h"
#include "Widget.h"

#include <algorithm>
#include <cmath>
#include <cwchar>
#include <functional>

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

bool ContainsChineseImpl(const std::wstring& text) {
    for (wchar_t ch : text) {
        const unsigned cp = static_cast<unsigned>(ch);
        if ((cp >= 0x3400 && cp <= 0x4DBF) || (cp >= 0x4E00 && cp <= 0x9FFF) ||
            (cp >= 0xF900 && cp <= 0xFAFF)) {
            return true;
        }
    }
    return false;
}

std::wstring FileNameFromPath(const std::wstring& path) {
    const size_t slash = path.find_last_of(L"\\/");
    return slash == std::wstring::npos ? path : path.substr(slash + 1);
}

} // namespace

EarthvoVm::EarthvoVm() {
    GenerateCommandValue.Set(std::make_shared<wui::RelayCommand>([this] { OnGenerate(); }));
    CancelCommandValue.Set(std::make_shared<wui::RelayCommand>([this] { OnCancel(); }));
    PlayCommandValue.Set(std::make_shared<wui::RelayCommand>([this] { OnPlay(); }));
    PauseCommandValue.Set(std::make_shared<wui::RelayCommand>([this] { OnPause(); }));
    StopCommandValue.Set(std::make_shared<wui::RelayCommand>([this] { OnStop(); }));
    ExportCommandValue.Set(std::make_shared<wui::RelayCommand>([this] { OnExport(); }));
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
    Make("Speed", Speed);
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
    Make("WarnVisible", WarnVisible);
    Make("CanUseVoiceprint", CanUseVoiceprint);
    Make("ExportButtonText", ExportButtonText);
    Make("TransportHint", TransportHint);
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
    Make("ClearTextCommand", ClearTextCommandValue);

    auto watch = [this](auto& property, auto handler) {
        auto callback = std::make_unique<PropertyCallback>(std::move(handler));
        property.Subscribe(callback.get());
        observers_.push_back(std::move(callback));
    };
    watch(Text, [this](const wui::Value&) { UpdateCharCount(); });
    watch(ConsentChecked, [this](const wui::Value&) {
        CanSaveVoiceprint.Set(analyzed_ && ConsentChecked.Get());
    });

    ResetWaveform();
    SetEngine("moss");
    SetExportFormat("wav");
    UpdateCharCount();
}

bool EarthvoVm::ContainsChinese(const std::wstring& text) { return ContainsChineseImpl(text); }

void EarthvoVm::UpdateCharCount() {
    CharCount.Set(std::to_wstring(Text.Get().size()) + L" 字");
}

void EarthvoVm::RefreshTabColors() {
    const wui::Color white = Color(1.0f, 1.0f, 1.0f);
    const wui::Color clear = Color(1.0f, 1.0f, 1.0f, 0.0f);
    const wui::Color wine = Color(0.557f, 0.106f, 0.322f);
    const wui::Color muted = Color(0.549f, 0.451f, 0.573f);

    MossTabBackground.Set(engine_ == "moss" ? white : clear);
    MossTabForeground.Set(engine_ == "moss" ? wine : muted);
    KokoroTabBackground.Set(engine_ == "kokoro" ? white : clear);
    KokoroTabForeground.Set(engine_ == "kokoro" ? wine : muted);
    WavTabBackground.Set(exportFormat_ == "wav" ? white : clear);
    WavTabForeground.Set(exportFormat_ == "wav" ? wine : muted);
    AacTabBackground.Set(exportFormat_ == "aac" ? white : clear);
    AacTabForeground.Set(exportFormat_ == "aac" ? wine : muted);
}

void EarthvoVm::RefreshVoices() {
    auto list = std::static_pointer_cast<wui::ObservableList<VoiceRow>>(Voices.Get());
    if (!list) return;
    list->Clear();

    if (engine_ == "moss") {
        auto a = std::make_shared<VoiceRow>();
        a->Name.Set(L"自然女声"); a->Meta.Set(L"zh-CN · 内置音色"); a->Tag.Set(L"中文");
        auto b = std::make_shared<VoiceRow>();
        b->Name.Set(L"自然男声"); b->Meta.Set(L"zh-CN · 内置音色"); b->Tag.Set(L"中文");
        auto c = std::make_shared<VoiceRow>();
        c->Name.Set(L"参考音频克隆");
        c->Meta.Set(activeVoiceprint_ ? L"当前：" + activeVoiceprint_->Name.Get() : L"3–10 秒清晰人声");
        c->Tag.Set(L"克隆");
        list->Add(a); list->Add(b); list->Add(c);
    } else {
        const wchar_t* names[] = {L"af_heart", L"af_bella", L"am_adam", L"bf_alice", L"bm_george"};
        const wchar_t* metas[] = {L"US · Female · A级", L"US · Female", L"US · Male", L"UK · Female", L"UK · Male"};
        for (int i = 0; i < 5; ++i) {
            auto row = std::make_shared<VoiceRow>();
            row->Name.Set(names[i]); row->Meta.Set(metas[i]); row->Tag.Set(L"EN");
            list->Add(row);
        }
    }
}

void EarthvoVm::SetEngine(const std::string& engine) {
    engine_ = engine;
    const bool moss = engine == "moss";
    EngineHint.Set(moss ? L"中文 / 多语言" : L"仅英文");
    EngineStat.Set(moss ? L"MOSS" : L"KOKORO");
    SampleRate.Set(moss ? L"48 kHz · Stereo" : L"24 kHz · Mono");
    CanUseVoiceprint.Set(moss);
    WarnVisible.Set(false);
    RefreshVoices();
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

    if (busy_) {
        progress_ = std::min(100.0f, progress_ + dt * 32.0f);
        UpdateProgress();
        changed = true;
        if (auto stream = std::dynamic_pointer_cast<wui::ChartStream>(Waveform.Get())) {
            for (int i = 0; i < 3; ++i) {
                wavePhase_ += 0.21f;
                stream->Push(std::sin(wavePhase_) * 0.42 + std::sin(wavePhase_ * 0.37f) * 0.18);
            }
        }
        if (progress_ >= 100.0f) {
            busy_ = false;
            CanGenerate.Set(true);
            CanCancel.Set(false);
            Status.Set(L"模型就绪");
            TransportHint.Set(L"可播放最新音频");
            WaveTime.Set(L"00:04");
            RtfText.Set(L"0.42");
            AddHistory(Text.Get(), L"自然女声", L"00:04");
        }
    }

    if (playing_) {
        if (auto stream = std::dynamic_pointer_cast<wui::ChartStream>(Waveform.Get())) {
            wavePhase_ += dt * 8.0f;
            stream->Push(std::sin(wavePhase_) * 0.42 + std::sin(wavePhase_ * 0.37f) * 0.18);
        }
        changed = true;
    }

    if (analyzing_) {
        analyzeProgress_ = std::min(100.0f, analyzeProgress_ + dt * 42.0f);
        AnalyzeButtonText.Set(analyzeProgress_ >= 100 ? L"分析完成" :
                              std::to_wstring(static_cast<int>(analyzeProgress_)) + L"%");
        changed = true;
        if (analyzeProgress_ >= 100.0f) {
            analyzing_ = false;
            analyzed_ = true;
            CanSaveVoiceprint.Set(ConsentChecked.Get());
            VoiceFileText.Set(L"分析完成 · 6.4s · 48 kHz · 16 RVQ");
        }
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
    if (engine_ == "kokoro" && ContainsChineseImpl(text)) {
        WarnVisible.Set(true);
        Status.Set(L"Kokoro 仅支持英文");
        return;
    }
    busy_ = true;
    playing_ = false;
    progress_ = 0.0f;
    WarnVisible.Set(false);
    Status.Set(L"生成中…");
    TransportHint.Set(L"合成中");
    CanGenerate.Set(false);
    CanCancel.Set(true);
    ResetWaveform();
    UpdateProgress();
}

void EarthvoVm::OnCancel() {
    if (!busy_) return;
    busy_ = false;
    progress_ = 0.0f;
    Status.Set(L"已取消");
    TransportHint.Set(L"生成已取消");
    CanGenerate.Set(true);
    CanCancel.Set(false);
    UpdateProgress();
}

void EarthvoVm::OnPlay() {
    if (progress_ < 100.0f) {
        Status.Set(L"请先生成音频");
        return;
    }
    playing_ = true;
    Status.Set(L"播放中…");
    TransportHint.Set(L"播放中");
}

void EarthvoVm::OnPause() {
    playing_ = false;
    Status.Set(L"已暂停");
    TransportHint.Set(L"播放已暂停");
}

void EarthvoVm::OnStop() {
    playing_ = false;
    Status.Set(L"模型就绪");
    TransportHint.Set(L"播放已停止");
}

void EarthvoVm::OnExport() {
    if (progress_ < 100.0f) {
        Status.Set(L"请先生成音频");
        return;
    }
    Status.Set(exportFormat_ == "wav" ? L"WAV 导出已触发（原型）" : L"AAC-LC 导出已触发（原型）");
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
    request.title = L"选择参考音频";
    request.defaultExtension = L"wav";
    request.filters = {{L"音频文件", L"*.wav;*.mp3;*.flac;*.m4a"}, {L"所有文件", L"*.*"}};
    const auto result = dialogs_->ShowOpen(request);
    if (!result.accepted || result.paths.empty()) return;
    pickedAudioPath_ = result.paths.front();
    analyzed_ = false;
    analyzing_ = false;
    analyzeProgress_ = 0.0f;
    VoiceFileText.Set(FileNameFromPath(pickedAudioPath_));
    AnalyzeButtonText.Set(L"分析音频");
    CanAnalyze.Set(true);
    CanSaveVoiceprint.Set(false);
}

void EarthvoVm::OnAnalyze() {
    if (pickedAudioPath_.empty()) return;
    analyzing_ = true;
    analyzed_ = false;
    analyzeProgress_ = 0.0f;
    CanAnalyze.Set(false);
    CanSaveVoiceprint.Set(false);
}

void EarthvoVm::OnSaveVoiceprint() {
    if (!analyzed_) {
        Status.Set(L"请先分析参考音频");
        return;
    }
    if (!ConsentChecked.Get()) {
        Status.Set(L"请先确认声音使用权");
        return;
    }
    std::wstring name = VoiceNameInput.Get();
    if (name.empty()) name = FileNameFromPath(pickedAudioPath_) + L" 声纹";
    auto row = std::make_shared<VoiceprintRow>();
    row->Name.Set(name);
    row->Meta.Set(L"6.4s · 48 kHz · 本机分析");
    row->UseText.Set(L"使用中");
    if (activeVoiceprint_) activeVoiceprint_->UseText.Set(L"选用");
    activeVoiceprint_ = row;
    voiceprintData_.push_back(row);
    auto list = std::static_pointer_cast<wui::ObservableList<VoiceprintRow>>(Voiceprints.Get());
    if (list) list->Add(row);
    VoiceprintName.Set(name);
    RefreshVoices();
    VoiceprintOpen.Set(false);
    pickedAudioPath_.clear();
    analyzed_ = false;
    VoiceFileText.Set(L"拖入或点击选择参考音频");
    VoiceNameInput.Set(L"");
    ConsentChecked.Set(false);
    AnalyzeButtonText.Set(L"分析音频");
    CanAnalyze.Set(false);
    CanSaveVoiceprint.Set(false);
    Status.Set(L"声纹已保存");
}

void EarthvoVm::OnDemo() {
    const bool moss = engine_ == "moss";
    AddHistory(moss ? L"会议将在五分钟后开始。" : L"The meeting will start in five minutes.", L"演示音色", L"00:03");
    AddHistory(moss ? L"请提前准备好你的问题。" : L"Please prepare your questions in advance.", L"演示音色", L"00:03");
    AddHistory(moss ? L"感谢大家今天的参与。" : L"Thanks everyone for joining today.", L"演示音色", L"00:03");
    WaveTime.Set(L"00:09");
}

void EarthvoVm::OnClearText() {
    Text.Set(L"");
}

} // namespace app
