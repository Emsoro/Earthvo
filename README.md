# Earthvo Studio

Earthvo Studio 是一个面向**本地语音合成**的 Windows 桌面工作台原型。当前仓库包含纯 C++ / Werfs 版本的主程序骨架、WAML 界面、MVVM ViewModel、模型下载脚本，以及早期 WPF UI 原型。

> 当前阶段：**P1 UI / 工程骨架**。生成进度、波形刷新、播放与导出等交互为原型模拟，尚未接入真实 TTS 后端。完整设计与阶段规划见 [`CODE_PLAN.md`](CODE_PLAN.md)。

![Earthvo Studio preview](preview.png)

## 当前功能

- 纯 C++ / Win32 主程序，基于 Werfs `SampleHost` 运行。
- WAML 声明式界面：文本输入、波形播放器、引擎选择、声音参数、最近生成、底部状态栏、MOSS 声纹库弹层。
- MVVM：`EarthvoVm` + `ObservableProperty` + `RelayCommand` + `ObservableList`。
- MOSS / Kokoro 引擎切换、WAV / AAC 导出格式切换。
- Kokoro 中文输入检测：选择 Kokoro 时若检测到中文字符会提示切换 MOSS。
- `ChartStream` 实时波形刷新模拟。
- Win32 文件对话框服务，用于选择 MOSS 声纹库参考音频。
- PerMonitorV2 DPI 感知与常规 Windows 窗口外框。
- `--selftest`：编译 WAML 并输出诊断信息。
- 保留 `WpfPrototype/` 作为早期 WPF UI 原型参考。

## 目录结构

```text
Earthvo/
├── CMakeLists.txt          # 纯 C++ / Werfs 构建入口
├── build.ps1               # PowerShell 快捷构建脚本
├── CODE_PLAN.md            # 架构设计、模型常量与开发阶段
├── README.md
├── resources/
│   ├── Earthvo.waml        # 主界面 WAML
│   ├── app.rc              # 图标与 WAML 资源
│   ├── app.manifest        # Common Controls / PerMonitorV2 DPI
│   └── app.ico
├── src/
│   ├── main.cpp            # 应用入口与自检
│   ├── EarthvoVm.h
│   └── EarthvoVm.cpp       # 命令、属性与原型交互逻辑
├── python/
│   └── download_models.py  # 开发期模型下载/检查脚本
├── models/                 # 本地模型目录（二进制文件不入库）
├── webdesign/              # 静态设计稿与预览图
├── WpfPrototype/           # 早期 WPF UI 原型
└── preview.png             # 当前界面预览
```

## 环境要求

- Windows 10 / 11 x64。
- Visual Studio 2022：Desktop development with C++（MSVC v143、Windows SDK）。
- CMake 3.25 或更高版本。
- Werfs UI 框架源码。默认路径为 `D:/Cplusplus/Werfs`，可通过 CMake 变量 `WUI_ROOT` 覆盖。
- 可选：Python 3.10+ 与 `modelscope`，仅用于下载模型。

> 本仓库不内置 Werfs 框架源码。CMake 会直接编译 `WUI_ROOT` 下的框架源文件。当前 WAML 使用到的常见属性需要框架提供相应支持，包括 `TextBlock.LineHeight`、`TextBlock.TextTrimming`、`TextBox.Background`、`TextBox.BorderThickness`、`StackPanel.Background`、`Slider.SmallChange`、`ProgressBar.Maximum` 和 `ProgressBar.Background`。

## 构建

在项目根目录执行：

```powershell
cmake -S . -B build -A x64 -DWUI_ROOT=D:/Cplusplus/Werfs
cmake --build build --config Release --parallel
```

也可以使用快捷脚本：

```powershell
.\build.ps1 -Config Release
.\build.ps1 -Config Release -Run
```

`build.ps1` 默认使用 `WUI_ROOT=D:/Cplusplus/Werfs`。如果 Werfs 位于其他路径，请先使用上面的 `cmake -S ... -DWUI_ROOT=...` 命令配置构建目录。

## 运行与自检

```powershell
.\build\Release\Earthvo.exe
.\build\Release\Earthvo.exe --selftest
```

`--selftest` 会加载并编译 `Earthvo.waml`，输出类似：

```text
Earthvo WAML compile: OK
```

自检后程序仍会进入主窗口。Debug 构建的可执行文件位于 `build\Debug\Earthvo.exe`。

## 模型

本地模型二进制文件不提交到 Git。开发期可使用脚本从 ModelScope 下载：

```powershell
pip install modelscope
python python/download_models.py --check
python python/download_models.py
python python/download_models.py --only kokoro
```

脚本支持的 `--only` 值：`moss_tts`、`moss_codec`、`kokoro`。模型会下载到 `models/` 下对应目录。产品运行时目标为纯 C++ 直接加载模型，不依赖 Python sidecar 或本地 HTTP 服务。

## 技术路线

1. **P1**： Werfs 工程骨架、WAML 界面、MVVM 与原型交互（当前阶段）。
2. **P2**： Kokoro 英文链路：文本前端、tokenizer、音色库、ONNX Runtime 推理。
3. **P3 / P4**：MOSS 文本前端、Global / Local Decoder、Codec 与中文生成。
4. **P5**：MOSS 声音克隆：参考音频读取、重采样、编码与 prompt codes。
5. **P6**：设置持久化、历史记录、日志、AAC 导出与打包。

规则：Kokoro 仅处理英文；中文输入统一使用 MOSS-TTS-Nano，不静默降级。

## 许可证

MIT License，详见 [`LICENSE`](LICENSE)。
