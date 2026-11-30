#pragma once

#include "ChartData.h"
#include "FileDialog.h"
#include "ITtsEngine.h"
#include "MossEngine.h"
#include "Mvvm.h"
#include "TtsJobManager.h"
#include "VoiceprintStore.h"
#include "WasapiPlayer.h"

#include <memory>
#include <string>
#include <vector>

namespace app {

class VoiceRow final : public wui::ObservableObject {
public:
    VoiceRow() {
        Make("Name", Name);
        Make("Meta", Meta);
        Make("Tag", Tag);
        Make("Id", Id);
        Make("Initial", Initial);
        Make("Avatar", Avatar);
    }

    wui::ObservableProperty<std::wstring> Name{"Name", L""};
    wui::ObservableProperty<std::wstring> Meta{"Meta", L""};
    wui::ObservableProperty<std::wstring> Tag{"Tag", L""};
    wui::ObservableProperty<std::wstring> Initial{"Initial", L""};
    wui::ObservableProperty<std::wstring> Avatar{"Avatar", L""};
    wui::ObservableProperty<std::wstring> Id{"Id", L""};
};

class HistoryRow final : public wui::ObservableObject {
public:
    HistoryRow() {
        Make("Text", Text);
        Make("Meta", Meta);
        Make("Duration", Duration);
    }

    wui::ObservableProperty<std::wstring> Text{"Text", L""};
    wui::ObservableProperty<std::wstring> Meta{"Meta", L""};
    wui::ObservableProperty<std::wstring> Duration{"Duration", L""};
};

class VoiceprintRow final : public wui::ObservableObject {
public:
    VoiceprintRow() {
        Make("Name", Name);
        Make("Meta", Meta);
        Make("UseText", UseText);
        Make("Id", Id);
        Make("Avatar", Avatar);
    }

    wui::ObservableProperty<std::wstring> Name{"Name", L""};
    wui::ObservableProperty<std::wstring> Meta{"Meta", L""};
    wui::ObservableProperty<std::wstring> UseText{"UseText", L"选用"};
    wui::ObservableProperty<std::wstring> Id{"Id", L""};
    wui::ObservableProperty<std::wstring> Avatar{"Avatar", L""};
};

class EarthvoVm final : public wui::ObservableObject {
public:
    EarthvoVm();

    bool Tick(float dt);
    void SetDialogService(wui::IFileDialogService* service) { dialogs_ = service; }

    wui::ObservableProperty<std::wstring> Text{"Text", L"欢迎使用 Earthvo。这是一款完全本地运行的语音合成工作台，支持中文与英文。"};
    wui::ObservableProperty<std::wstring> CharCount{"CharCount", L"0 字"};
    wui::ObservableProperty<std::wstring> Status{"Status", L"模型就绪"};
    wui::ObservableProperty<std::wstring> EngineHint{"EngineHint", L"中文 / 多语言"};
    wui::ObservableProperty<std::wstring> EngineStat{"EngineStat", L"MOSS"};
    wui::ObservableProperty<std::wstring> SampleRate{"SampleRate", L"48 kHz · Stereo"};
    wui::ObservableProperty<std::wstring> WaveTime{"WaveTime", L"00:00"};
    wui::ObservableProperty<std::wstring> RtfText{"RtfText", L"—"};
    wui::ObservableProperty<std::wstring> ProgressText{"ProgressText", L"READY"};
    wui::ObservableProperty<double> ProgressPercent{"ProgressPercent", 0.0};
    wui::ObservableProperty<double> PlaybackPercent{"PlaybackPercent", 0.0};
    wui::ObservableProperty<double> Speed{"Speed", 1.0};
    wui::ObservableProperty<std::wstring> SpeedText{"SpeedText", L"1.00x"};
    wui::ObservableProperty<double> VoiceIndex{"VoiceIndex", 0.0};

    wui::ObservableProperty<wui::Color> MossTabBackground{"MossTabBackground"};
    wui::ObservableProperty<wui::Color> MossTabForeground{"MossTabForeground"};
    wui::ObservableProperty<wui::Color> KokoroTabBackground{"KokoroTabBackground"};
    wui::ObservableProperty<wui::Color> KokoroTabForeground{"KokoroTabForeground"};
    wui::ObservableProperty<wui::Color> WavTabBackground{"WavTabBackground"};
    wui::ObservableProperty<wui::Color> WavTabForeground{"WavTabForeground"};
    wui::ObservableProperty<wui::Color> AacTabBackground{"AacTabBackground"};
    wui::ObservableProperty<wui::Color> AacTabForeground{"AacTabForeground"};

    wui::ObservableProperty<bool> CanGenerate{"CanGenerate", true};
    wui::ObservableProperty<bool> CanCancel{"CanCancel", false};
    wui::ObservableProperty<bool> CanAnalyze{"CanAnalyze", false};
    wui::ObservableProperty<bool> CanSaveVoiceprint{"CanSaveVoiceprint", false};
    wui::ObservableProperty<bool> VoiceprintOpen{"VoiceprintOpen", false};
    wui::ObservableProperty<bool> CanUseVoiceprint{"CanUseVoiceprint", true};
    wui::ObservableProperty<bool> CanChangeSpeed{"CanChangeSpeed", false};

    wui::ObservableProperty<std::wstring> ExportButtonText{"ExportButtonText", L"导出 WAV"};
    wui::ObservableProperty<std::wstring> TransportHint{"TransportHint", L"未生成音频"};
    wui::ObservableProperty<std::wstring> OutputPathText{"OutputPathText", L"尚未生成音频"};
    wui::ObservableProperty<std::wstring> OutputPath{"OutputPath", L""};
    wui::ObservableProperty<std::wstring> VoiceprintName{"VoiceprintName", L"未添加克隆声纹"};
    wui::ObservableProperty<std::wstring> VoiceFileText{"VoiceFileText", L"拖入或点击选择参考音频"};
    wui::ObservableProperty<std::wstring> VoiceNameInput{"VoiceNameInput", L""};
    wui::ObservableProperty<std::wstring> AnalyzeButtonText{"AnalyzeButtonText", L"分析音频"};
    wui::ObservableProperty<bool> ConsentChecked{"ConsentChecked", false};

    wui::ObservableProperty<wui::RefPtr> Waveform{"Waveform"};
    wui::ObservableProperty<wui::RefPtr> Voices{"Voices"};
    wui::ObservableProperty<wui::RefPtr> History{"History"};
    wui::ObservableProperty<wui::RefPtr> Voiceprints{"Voiceprints"};

    wui::ObservableProperty<wui::RefPtr> GenerateCommandValue{"GenerateCommand"};
    wui::ObservableProperty<wui::RefPtr> CancelCommandValue{"CancelCommand"};
    wui::ObservableProperty<wui::RefPtr> PlayCommandValue{"PlayCommand"};
    wui::ObservableProperty<wui::RefPtr> PauseCommandValue{"PauseCommand"};
    wui::ObservableProperty<wui::RefPtr> StopCommandValue{"StopCommand"};
    wui::ObservableProperty<wui::RefPtr> ExportCommandValue{"ExportCommand"};
    wui::ObservableProperty<wui::RefPtr> OpenOutputFolderCommandValue{"OpenOutputFolderCommand"};
    wui::ObservableProperty<wui::RefPtr> MossCommandValue{"MossCommand"};
    wui::ObservableProperty<wui::RefPtr> KokoroCommandValue{"KokoroCommand"};
    wui::ObservableProperty<wui::RefPtr> WavCommandValue{"WavCommand"};
    wui::ObservableProperty<wui::RefPtr> AacCommandValue{"AacCommand"};
    wui::ObservableProperty<wui::RefPtr> VoiceprintCommandValue{"VoiceprintCommand"};
    wui::ObservableProperty<wui::RefPtr> PickAudioCommandValue{"PickAudioCommand"};
    wui::ObservableProperty<wui::RefPtr> AnalyzeCommandValue{"AnalyzeCommand"};
    wui::ObservableProperty<wui::RefPtr> SaveVoiceprintCommandValue{"SaveVoiceprintCommand"};
    wui::ObservableProperty<wui::RefPtr> CloseVoiceprintCommandValue{"CloseVoiceprintCommand"};
    wui::ObservableProperty<wui::RefPtr> DemoCommandValue{"DemoCommand"};
    wui::ObservableProperty<wui::RefPtr> ChineseExampleCommandValue{"ChineseExampleCommand"};
    wui::ObservableProperty<wui::RefPtr> EnglishExampleCommandValue{"EnglishExampleCommand"};
    wui::ObservableProperty<wui::RefPtr> ClearTextCommandValue{"ClearTextCommand"};

private:
    void OnGenerate();
    void OnCancel();
    void OnPlay();
    void OnPause();
    void OnStop();
    void OnExport();
    void OnOpenOutputFolder();
    void OnMoss();
    void OnKokoro();
    void OnWav();
    void OnAac();
    void OnVoiceprint();
    void OnPickAudio();
    void OnAnalyze();
    void OnSaveVoiceprint();
    void OnCloseVoiceprint();
    void OnDemo();
    void OnChineseExample();
    void OnEnglishExample();
    void OnClearText();

    void SetEngine(const std::string& engine);
    void SetExportFormat(const std::string& format);
    void UpdateVoiceSelection();
    std::wstring CurrentVoiceLabel() const;
    std::wstring OutputFileBase() const;
    bool DrainBackendEvents();
    void RefreshVoices();
    void RefreshVoiceprints();
    void RefreshTabColors();
    void UpdateCharCount();
    void UpdateSpeedText();
    void UpdateProgress();
    void ResetWaveform();
    void AddHistory(const std::wstring& text, const std::wstring& voice, const std::wstring& duration);

    std::string engine_ = "moss";
    std::string exportFormat_ = "wav";
    bool busy_ = false;
    bool playing_ = false;
    bool analyzing_ = false;
    bool analyzed_ = false;
    bool settingVoiceIndex_ = false;
    float progress_ = 0.0f;
    float wavePhase_ = 0.0f;
    size_t waveIndex_ = 0;
    std::wstring pickedAudioPath_;
    std::shared_ptr<VoiceprintRow> activeVoiceprint_;
    std::string activeVoiceprintId_;
    earthvo::VoiceprintProfile pendingProfile_;
    wui::IFileDialogService* dialogs_ = nullptr;
    std::vector<std::unique_ptr<wui::IPropertyObserver>> observers_;

    std::shared_ptr<earthvo::ITtsEngine> ttsEngine_;
    std::shared_ptr<earthvo::MossEngine> mossEngine_;
    std::shared_ptr<earthvo::VoiceprintStore> voiceprintStore_;
    std::shared_ptr<earthvo::TtsJobManager> jobs_;
    std::unique_ptr<earthvo::WasapiPlayer> player_;
    earthvo::TtsResult lastResult_;
    earthvo::CancelFlag cancel_;
    std::string voiceName_ = "af_heart";
    bool audioReady_ = false;
};

} // namespace app
