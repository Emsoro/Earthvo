using System.Collections.ObjectModel;
using System.Text.RegularExpressions;
using System.Windows;
using System.Windows.Controls;
using System.Windows.Controls.Primitives;
using System.Windows.Input;
using System.Windows.Media;
using System.Windows.Threading;
using Microsoft.Win32;

namespace WpfPrototype;

public sealed class VoiceItem
{
    public string Name { get; set; } = "";
    public string Meta { get; set; } = "";
    public string Tag { get; set; } = "";
    public string Initial => Name.Length > 0 ? Name[0].ToString().ToUpperInvariant() : "?";
    public Brush Background { get; set; } = Brushes.White;
    public Brush Avatar { get; set; } = Brushes.IndianRed;
}

public sealed class ClipItem
{
    public string Text { get; set; } = "";
    public string Meta { get; set; } = "";
    public string Duration { get; set; } = "";
}

public sealed class VoiceprintItem
{
    public int Id { get; set; }
    public string Name { get; set; } = "";
    public string Meta { get; set; } = "";
    public string UseText { get; set; } = "选用";
    public Brush Background { get; set; } = Brushes.White;
    public string Initial => Name.Length > 0 ? Name[0].ToString().ToUpperInvariant() : "?";
}

public partial class MainWindow : Window
{
    private readonly ObservableCollection<VoiceItem> _voices = new();
    private readonly ObservableCollection<ClipItem> _history = new();
    private readonly ObservableCollection<VoiceprintItem> _voiceprints = new();
    private readonly List<VoiceprintItem> _voiceprintData = new();
    private readonly Random _rng = new(2026);

    private DispatcherTimer? _generateTimer;
    private DispatcherTimer? _playTimer;
    private DispatcherTimer? _analyzeTimer;
    private DispatcherTimer? _toastTimer;

    private string _engine = "moss";
    private string _exportFormat = "wav";
    private string _currentVoice = "自然女声";
    private string _pickedFile = "";
    private bool _busy;
    private bool _analyzed;
    private double _progress;
    private int _analyzeProgress;
    private VoiceprintItem? _activeVoiceprint;

    public MainWindow()
    {
        InitializeComponent();

        WaveGrid.Columns = 66;
        VoicePreviewGrid.Columns = 48;
        VoiceList.ItemsSource = _voices;
        HistoryList.ItemsSource = _history;
        VoiceprintList.ItemsSource = _voiceprints;

        RenderWave();
        SetEngine("moss");
        UpdateCharCount();
        SetExportFormat("wav");
    }

    private static Brush BrushFromHex(string hex) => new SolidColorBrush((Color)ColorConverter.ConvertFromString(hex));

    private void ShowToast(string message)
    {
        ToastText.Text = message;
        Toast.Visibility = Visibility.Visible;
        _toastTimer?.Stop();
        _toastTimer = new DispatcherTimer { Interval = TimeSpan.FromMilliseconds(2100) };
        _toastTimer.Tick += (_, _) => { Toast.Visibility = Visibility.Collapsed; _toastTimer?.Stop(); };
        _toastTimer.Start();
    }

    private void RenderWave()
    {
        WaveGrid.Children.Clear();
        var brush = (Brush)FindResource("WaveBrush");
        for (var i = 0; i < 66; i++)
        {
            var bar = new Border
            {
                Background = brush,
                CornerRadius = new CornerRadius(3),
                Height = 10 + _rng.Next(0, 80),
                VerticalAlignment = VerticalAlignment.Bottom,
                Margin = new Thickness(1, 0, 1, 0)
            };
            WaveGrid.Children.Add(bar);
        }
    }

    private void RenderVoicePreview()
    {
        VoicePreviewGrid.Children.Clear();
        var brush = (Brush)FindResource("WaveBrush");
        for (var i = 0; i < 48; i++)
        {
            var bar = new Border
            {
                Background = brush,
                CornerRadius = new CornerRadius(3),
                Height = 10 + _rng.Next(0, 76),
                VerticalAlignment = VerticalAlignment.Bottom,
                Margin = new Thickness(1, 0, 1, 0)
            };
            VoicePreviewGrid.Children.Add(bar);
        }
    }

    private void AnimateWave(UniformGrid grid)
    {
        foreach (var child in grid.Children)
        {
            if (child is Border bar)
            {
                bar.Height = 10 + _rng.Next(0, 80);
            }
        }
    }

    private void SetProgress(double value)
    {
        _progress = value;
        ProgressBar.Value = value;
        RingText.Text = value <= 0 ? "READY" : $"{Math.Round(value)}%";
        RingSmall.Text = value >= 100 ? "DONE" : value > 0 ? "RUNNING" : "CPU";
    }

    private void LoadVoices(bool selectFirst = true)
    {
        _voices.Clear();

        if (_engine == "moss")
        {
            var cloneMeta = _activeVoiceprint is null ? "3–10 秒清晰人声" : "当前：" + _activeVoiceprint.Name;
            _voices.Add(new VoiceItem { Name = "自然女声", Meta = "zh-CN · 内置音色", Tag = "中文", Avatar = BrushFromHex("#8E1B52") });
            _voices.Add(new VoiceItem { Name = "自然男声", Meta = "zh-CN · 内置音色", Tag = "中文", Avatar = BrushFromHex("#4C7BFF") });
            _voices.Add(new VoiceItem { Name = "参考音频克隆", Meta = cloneMeta, Tag = "克隆", Avatar = BrushFromHex("#FFC857") });
        }
        else
        {
            _voices.Add(new VoiceItem { Name = "af_heart", Meta = "US · Female · A级", Tag = "EN", Avatar = BrushFromHex("#8E1B52") });
            _voices.Add(new VoiceItem { Name = "af_bella", Meta = "US · Female", Tag = "EN", Avatar = BrushFromHex("#8E1B52") });
            _voices.Add(new VoiceItem { Name = "am_adam", Meta = "US · Male", Tag = "EN", Avatar = BrushFromHex("#4C7BFF") });
            _voices.Add(new VoiceItem { Name = "bf_alice", Meta = "UK · Female", Tag = "EN", Avatar = BrushFromHex("#FFC857") });
            _voices.Add(new VoiceItem { Name = "bm_george", Meta = "UK · Male", Tag = "EN", Avatar = BrushFromHex("#4C7BFF") });
        }

        if (selectFirst)
        {
            _currentVoice = _voices[0].Name;
        }

        RefreshVoiceBackgrounds();
    }

    private void RefreshVoiceBackgrounds()
    {
        foreach (var voice in _voices)
        {
            voice.Background = voice.Name == _currentVoice ? BrushFromHex("#FDEEF5") : Brushes.White;
        }
        VoiceList.Items.Refresh();
    }

    private void SetEngine(string engine)
    {
        _engine = engine;
        MossTab.Background = engine == "moss" ? Brushes.White : Brushes.Transparent;
        MossTab.Foreground = engine == "moss" ? BrushFromHex("#8E1B52") : BrushFromHex("#8B7E8E");
        KokoroTab.Background = engine == "kokoro" ? Brushes.White : Brushes.Transparent;
        KokoroTab.Foreground = engine == "kokoro" ? BrushFromHex("#8E1B52") : BrushFromHex("#8B7E8E");
        EngineHint.Text = engine == "moss" ? "中文 / 多语言" : "仅英文";

        LangZh.IsEnabled = engine == "moss";
        if (engine == "kokoro")
        {
            LangEn.IsChecked = true;
            VoiceprintButton.IsEnabled = false;
            WaveRate.Text = "24 kHz · Mono";
            SrStat.Text = "24 kHz · Mono";
        }
        else
        {
            LangAuto.IsChecked = true;
            VoiceprintButton.IsEnabled = true;
            WaveRate.Text = "48 kHz · Stereo";
            SrStat.Text = "48 kHz · Stereo";
        }

        WarnNote.Visibility = Visibility.Collapsed;
        EngineStat.Text = engine.ToUpperInvariant();
        LoadVoices();
        UpdateVoiceprintLabel();
    }

    private void UpdateCharCount()
    {
        if (CharCount is null || InputTextBox is null) return;
        CharCount.Text = $"{InputTextBox.Text.Length} 字";
    }

    private void AddHistory(string text, string voice, string duration)
    {
        _history.Insert(0, new ClipItem
        {
            Text = text,
            Meta = $"{_engine.ToUpperInvariant()} · {voice} · {DateTime.Now:HH:mm}",
            Duration = duration
        });
        while (_history.Count > 5) _history.RemoveAt(_history.Count - 1);
    }

    private void SetBusy(bool busy)
    {
        _busy = busy;
        GenerateButton.IsEnabled = !busy;
        CancelButton.IsEnabled = busy;
        StatusDot.Fill = busy ? BrushFromHex("#FF6F61") : BrushFromHex("#2FA37A");
        StatusText.Text = busy ? "生成中…" : "模型就绪";
        PlayerHint.Text = busy ? "合成中" : "可播放";
        TransportHint.Text = busy ? "合成中" : "可播放最新音频";
    }

    private void Generate_Click(object sender, RoutedEventArgs e)
    {
        if (_busy) return;
        var text = InputTextBox.Text.Trim();
        if (string.IsNullOrWhiteSpace(text))
        {
            ShowToast("请先输入文本");
            return;
        }

        if (_engine == "kokoro" && Regex.IsMatch(text, "[\u4e00-\u9fff]"))
        {
            WarnNote.Visibility = Visibility.Visible;
            ShowToast("Kokoro 仅支持英文，请切换 MOSS");
            return;
        }

        if (_engine == "moss" && _currentVoice == "参考音频克隆" && _activeVoiceprint is null)
        {
            OpenVoiceModal();
            ShowToast("请先添加或选择克隆声纹");
            return;
        }

        SetBusy(true);
        SetProgress(0);
        _generateTimer?.Stop();
        _generateTimer = new DispatcherTimer { Interval = TimeSpan.FromMilliseconds(240) };
        _generateTimer.Tick += (_, _) =>
        {
            var next = Math.Min(100, _progress + 5 + _rng.Next(0, 9));
            SetProgress(next);
            AnimateWave(WaveGrid);
            if (next >= 100)
            {
                _generateTimer?.Stop();
                SetBusy(false);
                var seconds = Math.Max(2, text.Length / (_engine == "moss" ? 10 : 15));
                var duration = $"00:{seconds:00}";
                WaveTime.Text = duration;
                var voiceLabel = _currentVoice == "参考音频克隆" && _activeVoiceprint is not null
                    ? "克隆:" + _activeVoiceprint.Name
                    : _currentVoice;
                AddHistory(text, voiceLabel, duration);
                RtfStat.Text = (0.32 + _rng.NextDouble() * 0.22).ToString("0.00");
                RenderWave();
                ShowToast("生成完成");
            }
        };
        _generateTimer.Start();
    }

    private void Cancel_Click(object sender, RoutedEventArgs e)
    {
        if (!_busy) return;
        _generateTimer?.Stop();
        SetBusy(false);
        SetProgress(0);
        StatusText.Text = "已取消";
        TransportHint.Text = "生成已取消";
    }

    private void Play_Click(object sender, RoutedEventArgs e)
    {
        if (_progress < 100)
        {
            ShowToast("请先生成音频");
            return;
        }
        StatusDot.Fill = BrushFromHex("#FF6F61");
        StatusText.Text = "播放中…";
        TransportHint.Text = "播放中";
        _playTimer?.Stop();
        var p = 0;
        _playTimer = new DispatcherTimer { Interval = TimeSpan.FromMilliseconds(110) };
        _playTimer.Tick += (_, _) =>
        {
            p += 4;
            AnimateWave(WaveGrid);
            if (p >= 100)
            {
                _playTimer?.Stop();
                StatusDot.Fill = BrushFromHex("#2FA37A");
                StatusText.Text = "模型就绪";
                TransportHint.Text = "播放结束";
            }
        };
        _playTimer.Start();
    }

    private void Pause_Click(object sender, RoutedEventArgs e)
    {
        _playTimer?.Stop();
        StatusDot.Fill = BrushFromHex("#2FA37A");
        StatusText.Text = "已暂停";
        TransportHint.Text = "播放已暂停";
    }

    private void Stop_Click(object sender, RoutedEventArgs e)
    {
        _playTimer?.Stop();
        StatusDot.Fill = BrushFromHex("#2FA37A");
        StatusText.Text = "模型就绪";
        TransportHint.Text = "播放已停止";
    }

    private void SetExportFormat(string format)
    {
        _exportFormat = format;
        WavFormatButton.Background = format == "wav" ? Brushes.White : Brushes.Transparent;
        WavFormatButton.Foreground = format == "wav" ? BrushFromHex("#8E1B52") : BrushFromHex("#8B7E8E");
        AacFormatButton.Background = format == "aac" ? Brushes.White : Brushes.Transparent;
        AacFormatButton.Foreground = format == "aac" ? BrushFromHex("#8E1B52") : BrushFromHex("#8B7E8E");
        ExportButton.Content = format == "wav" ? "导出 WAV" : "导出 AAC";
        TransportHint.Text = format == "wav" ? "无损导出" : "有损压缩 · 192 kbps";
    }

    private void WavFormat_Click(object sender, RoutedEventArgs e) => SetExportFormat("wav");
    private void AacFormat_Click(object sender, RoutedEventArgs e) => SetExportFormat("aac");

    private void Export_Click(object sender, RoutedEventArgs e)
    {
        if (_progress < 100)
        {
            ShowToast("请先生成音频");
            return;
        }
        ShowToast(_exportFormat == "wav" ? "WAV 导出已触发（原型）" : "AAC-LC 导出已触发（原型）");
    }

    private void MossTab_Click(object sender, RoutedEventArgs e) => SetEngine("moss");
    private void KokoroTab_Click(object sender, RoutedEventArgs e) => SetEngine("kokoro");

    private void VoiceList_SelectionChanged(object sender, SelectionChangedEventArgs e)
    {
        if (VoiceList.SelectedItem is not VoiceItem item) return;
        _currentVoice = item.Name;
        RefreshVoiceBackgrounds();
        if (item.Name == "参考音频克隆" && _engine == "moss") OpenVoiceModal();
    }

    private void SpeedSlider_ValueChanged(object sender, RoutedPropertyChangedEventArgs<double> e)
    {
        if (SpeedValue is null) return;
        SpeedValue.Text = SpeedSlider.Value.ToString("0.00") + "x";
    }

    private void ChineseSample_Click(object sender, RoutedEventArgs e)
    {
        InputTextBox.Text = "欢迎使用 Earthvo。中文合成由 MOSS-TTS-Nano 完成，支持自然语音与声音克隆。";
    }

    private void EnglishSample_Click(object sender, RoutedEventArgs e)
    {
        InputTextBox.Text = "Life is like a box of chocolates. You never know what you are gonna get.";
    }

    private void ClearText_Click(object sender, RoutedEventArgs e)
    {
        InputTextBox.Clear();
        InputTextBox.Focus();
    }

    private void InputTextBox_TextChanged(object sender, TextChangedEventArgs e) => UpdateCharCount();

    private void Demo_Click(object sender, RoutedEventArgs e)
    {
        var seq = _engine == "moss"
            ? new[] { "会议将在五分钟后开始。", "请提前准备好你的问题。", "感谢大家今天的参与。" }
            : new[] { "The meeting will start in five minutes.", "Please prepare your questions in advance.", "Thanks everyone for joining today." };
        foreach (var s in seq) AddHistory(s, "演示音色", "00:03");
        WaveTime.Text = "00:09";
        RenderWave();
        ShowToast("演示记录已添加");
    }

    private void OpenVoiceModal()
    {
        if (_engine != "moss") return;
        VoiceModal.Visibility = Visibility.Visible;
        RefreshVoiceprintList();
    }

    private void CloseVoiceModal()
    {
        VoiceModal.Visibility = Visibility.Collapsed;
        _analyzeTimer?.Stop();
    }

    private void VoiceprintButton_Click(object sender, RoutedEventArgs e) => OpenVoiceModal();
    private void CloseVoiceModal_Click(object sender, RoutedEventArgs e) => CloseVoiceModal();

    private void PickFile_Click(object sender, RoutedEventArgs e)
    {
        var dialog = new OpenFileDialog
        {
            Title = "选择参考音频",
            Filter = "音频文件|*.wav;*.mp3;*.flac;*.m4a|所有文件|*.*"
        };
        if (dialog.ShowDialog() != true) return;

        _pickedFile = dialog.FileName;
        _analyzed = false;
        PickedFileText.Text = System.IO.Path.GetFileName(_pickedFile);
        PickFileHint.Text = "已选择 · 等待分析 · 建议 3–10 秒清晰人声";
        AnalyzeButton.IsEnabled = true;
        AnalyzeButton.Content = "分析音频";
        SaveVoiceButton.IsEnabled = false;
        RenderVoicePreview();
    }

    private void Analyze_Click(object sender, RoutedEventArgs e)
    {
        if (string.IsNullOrWhiteSpace(_pickedFile)) return;
        _analyzeProgress = 0;
        AnalyzeButton.IsEnabled = false;
        _analyzeTimer?.Stop();
        _analyzeTimer = new DispatcherTimer { Interval = TimeSpan.FromMilliseconds(140) };
        _analyzeTimer.Tick += (_, _) =>
        {
            _analyzeProgress = Math.Min(100, _analyzeProgress + 12);
            AnalyzeButton.Content = $"分析中 {_analyzeProgress}%";
            AnimateWave(VoicePreviewGrid);
            if (_analyzeProgress >= 100)
            {
                _analyzeTimer?.Stop();
                _analyzed = true;
                AnalyzeButton.Content = "分析完成";
                PickFileHint.Text = "分析完成 · 6.4s · 48 kHz · 16 RVQ";
                SaveVoiceButton.IsEnabled = true;
            }
        };
        _analyzeTimer.Start();
    }

    private void ResetVoiceForm_Click(object sender, RoutedEventArgs e)
    {
        _analyzeTimer?.Stop();
        _pickedFile = "";
        _analyzed = false;
        _analyzeProgress = 0;
        PickedFileText.Text = "拖入或点击选择参考音频";
        PickFileHint.Text = "建议 3–10 秒清晰人声 · 48 kHz / WAV 最佳";
        VoiceNameInput.Clear();
        ConsentCheck.IsChecked = false;
        AnalyzeButton.IsEnabled = false;
        AnalyzeButton.Content = "分析音频";
        SaveVoiceButton.IsEnabled = false;
        VoicePreviewGrid.Children.Clear();
    }

    private void SaveVoice_Click(object sender, RoutedEventArgs e)
    {
        if (!_analyzed)
        {
            ShowToast("请先分析参考音频");
            return;
        }
        if (ConsentCheck.IsChecked != true)
        {
            ShowToast("请先确认声音使用权");
            return;
        }

        var fallback = System.IO.Path.GetFileNameWithoutExtension(_pickedFile) + " 声纹";
        var name = string.IsNullOrWhiteSpace(VoiceNameInput.Text) ? fallback : VoiceNameInput.Text.Trim();
        var item = new VoiceprintItem
        {
            Id = DateTime.Now.Millisecond + _voiceprintData.Count,
            Name = name,
            Meta = "6.4s · 48 kHz · 本机分析"
        };
        _voiceprintData.Insert(0, item);
        _activeVoiceprint = _voiceprintData[0];
        _currentVoice = "参考音频克隆";
        RefreshVoiceprintList();
        UpdateVoiceprintLabel();
        LoadVoices(false);
        VoiceList.SelectedItem = _voices.FirstOrDefault(v => v.Name == "参考音频克隆");
        ResetVoiceForm_Click(sender, e);
        CloseVoiceModal();
        ShowToast("声纹已保存并设为当前");
    }

    private void RefreshVoiceprintList()
    {
        _voiceprints.Clear();
        foreach (var vp in _voiceprintData)
        {
            var isActive = _activeVoiceprint?.Id == vp.Id;
            _voiceprints.Add(new VoiceprintItem
            {
                Id = vp.Id,
                Name = vp.Name,
                Meta = vp.Meta,
                UseText = isActive ? "使用中" : "选用",
                Background = isActive ? BrushFromHex("#FDEEF5") : Brushes.White
            });
        }
    }

    private void UpdateVoiceprintLabel()
    {
        VoiceprintName.Text = _activeVoiceprint?.Name ?? "未添加克隆声纹";
        if (_engine == "moss") LoadVoices(false);
    }

    private void UseVoiceprint_Click(object sender, RoutedEventArgs e)
    {
        if (sender is not Button button || button.Tag is not VoiceprintItem item) return;
        _activeVoiceprint = _voiceprintData.FirstOrDefault(v => v.Id == item.Id);
        _currentVoice = "参考音频克隆";
        RefreshVoiceprintList();
        UpdateVoiceprintLabel();
        LoadVoices(false);
        VoiceList.SelectedItem = _voices.FirstOrDefault(v => v.Name == "参考音频克隆");
        ShowToast("已切换声纹：" + item.Name);
    }

    private void DeleteVoiceprint_Click(object sender, RoutedEventArgs e)
    {
        if (sender is not Button button || button.Tag is not VoiceprintItem item) return;
        _voiceprintData.RemoveAll(v => v.Id == item.Id);
        if (_activeVoiceprint?.Id == item.Id)
        {
            _activeVoiceprint = _voiceprintData.FirstOrDefault();
            if (_activeVoiceprint is null && _currentVoice == "参考音频克隆") _currentVoice = "自然女声";
        }
        RefreshVoiceprintList();
        UpdateVoiceprintLabel();
        LoadVoices(false);
        ShowToast("声纹已删除");
    }
}
