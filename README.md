# Earthvo

Earthvo是一个面向**本地语音合成**的 Windows 桌面工作台。当前版本为 **1.1.0**，包含纯 C++ / Werfs 主程序、WAML 界面、MVVM ViewModel、真实 ONNX Runtime 推理、MOSS 声音克隆、Kokoro 1.1 中文音色、WAV / AAC 导出与静态/动态两种构建方式。

> 当前阶段：**v1.1.0 发布**。在 v1.0.0 产品化基础上，新增 Kokoro v1.1-zh FP16 默认模型、注音 G2P、可显示中文音色、按引擎/性别重新映射的 SVG 头像、播放进度与计时、示例文本按钮和更干净的播放链路。完整设计与阶段规划见 [`CODE_PLAN.md`](CODE_PLAN.md)。

![Earthvo preview](preview.png)

通过网盘分享的文件：models 下载后放到exe同级目录
链接: https://pan.baidu.com/s/1k3lryD2mvz81AbwT7cngqw?pwd=n7br 提取码: n7br

## 当前功能

- 纯 C++ / Win32 主程序，基于 Werfs `SampleHost` 运行。
- WAML 声明式界面：文本输入、波形播放器、引擎选择、声音参数、最近生成、底部状态栏、MOSS 声纹库弹层。
- MVVM：`EarthvoVm` + `ObservableProperty` + `RelayCommand` + `ObservableList`。
- MOSS-TTS-Nano 中文生成：C++ tokenizer、文本前端、Global / Local Decoder、RVQ Codec、48 kHz stereo 输出。
- MOSS 音色列表直接读取 manifest 的全部 18 个内置音色，并显示 `Chinese Male / Chinese Female` 等性别分组。
- 音色头像使用 `assets` 下的 SVG 图标；Werfs 集成 LunaSVG，支持完整 SVG path 光栅化。
- Kokoro-82M v1.1-zh FP16 生成：英文 tokenizer、注音 G2P、音色库与 ONNX Runtime 推理；`zf_/zm_` 中文音色可作为实验音色使用。
- MOSS 声音克隆：3–10 秒 WAV 参考音频、48 kHz stereo 准备、Codec encode、prompt codes 注入与声纹库持久化。
- 声纹分析在单推理 worker 上异步执行，不阻塞 UI；保存前必须确认声音使用权。
- WAV 导出与 WASAPI 播放；AAC-LC `.m4a` 导出（Media Foundation，192 kbps）。
- 生成完成自动保存到 `outputs/`，文件名规则为 `引擎名_音色名_时间.wav`；导出默认文件名同理，导出后界面显示实际文件路径。
- 声纹库保存在 `voiceprints/voiceprints.json`。两个目录后续由设置页配置，当前可用 `EARTHVO_OUTPUT_DIR`、`EARTHVO_VOICEPRINT_STORE` 覆盖。
- Kokoro 默认使用 v1.1-zh FP16 模型；v1.0 模型已移除。
- 示例文本按钮可随机载入内置中文/英文示例，内容由 `中英文示例.txt` 生成到代码中。
- `ChartStream` 生成期间实时刷新；播放期间显示播放进度条与 `当前时间 / 总时间`，播放链路含 DC 过滤、淡入淡出、按声道重采样和启动预填充。
- 生成进度、RTF 与最近生成记录可见。
- Win32 文件对话框服务，用于选择参考音频与导出文件。
- PerMonitorV2 DPI 感知与常规 Windows 窗口外框。
- `--selftest` 编译 WAML；`MossSmokeTest.exe` 覆盖后端全链路。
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
│   ├── EarthvoVm.h/.cpp    # 命令、属性与 UI 状态
│   ├── engine/             # TTS 引擎、任务队列、声纹库
│   ├── audio/              # WAV 读写、播放、参考音频准备
│   ├── ort/                # ONNX Runtime 封装
│   ├── text/               # 文本归一化、G2P、UTF-8 工具
│   ├── infra/              # JSON、模型路径
│   └── assets/avatars/     # SVG 头像源素材（构建时嵌入 EXE）
├── tools/                  # 后端冒烟测试
├── sample/                 # 本地生成的克隆样本/图标（不入库）
├── python/
│   └── download_models.py  # 开发期模型下载/检查脚本
├── models/                 # 本地模型暂存目录（不入库，构建时复制到 exe 同级）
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

默认构建动态 DLL 版本（DLL 放在 `build\Release`，模型放在 `build\Release\models`）。静态版本使用独立目录 `build-static`，通过 vcpkg 的 `x64-windows-static` 静态链接 ONNX Runtime 和 CRT，同时直接编译 espeak-ng 静态库：

```powershell
vcpkg install onnxruntime:x64-windows-static
.\build.ps1 -Config Release -Static
```

同时构建 Werfs 单元测试：

```powershell
.\build.ps1 -Config Release -Tests
```

CMake 侧对应选项为 `-DEARTHVO_STATIC_RUNTIME=ON/OFF`。SVG 头像在 `src/assets/avatars/`，构建时通过 `resources/app.rc` 嵌入 EXE，运行时不再依赖这些松散文件。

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

后端全链路冒烟测试（需要本地模型二进制）：

```powershell
.\build\Release\MossSmokeTest.exe
```

该测试会依次验证 tokenizer、文本前端、prefill/decode_step、MOSS 合成、参考音频 encode、prompt codes 注入和声纹库 JSON 回读，并在 `sample/` 下生成：

- `clone_reference.wav`：5 秒参考音频。
- `voiceprints/voiceprints.json`：测试声纹档案。
- `clone_output.wav`：使用该声纹生成的克隆样本。
- `clone_output.m4a`：同一克隆样本的 AAC-LC 编码结果。

## 模型

`models/` 整个目录不提交到 Git。开发期可使用脚本从 ModelScope 下载到该目录，构建时会自动增量复制到 `build\Release\models\`（exe 同级）。运行时只从 exe 同级目录查找模型，不再搜索项目源码目录。可通过 `EARTHVO_MODEL_ROOT` 显式覆盖。

开发期下载命令：

```powershell
pip install modelscope
python python/download_models.py --check
python python/download_models.py
python python/download_models.py --only kokoro
```

脚本支持的 `--only` 值：`moss_tts`、`moss_codec`、`kokoro`。模型会下载到 `models/` 下对应目录。产品运行时目标为纯 C++ 直接加载模型，不依赖 Python sidecar 或本地 HTTP 服务。

### Kokoro 模型

当前仅内置修复版 v1.1-zh FP16：

```text
models/kokoro/Kokoro-82M-v1.1-zh-ONNX-fp16
```

默认加载：

```text
onnx/model_fp16.onnx
```

如需替换为其他兼容模型，可在启动应用或冒烟测试前设置：

```powershell
$env:EARTHVO_KOKORO_MODEL_ROOT = 'kokoro/Kokoro-82M-v1.1-zh-ONNX-fp16'
$env:EARTHVO_KOKORO_MODEL_FILE = 'onnx/model_fp16.onnx'
```

v1.1-zh 使用注音符号 G2P，`zf_/zm_` 中文音色可正常显示，不再套用 v1.0 的 `0.8x` 语速补偿。

## 技术路线

1. **P1**：Werfs 工程骨架、WAML 界面、MVVM 与原型交互（已完成）。
2. **P2**：Kokoro 英文链路：文本前端、tokenizer、音色库、ONNX Runtime 推理（已完成）。
3. **P3 / P4**：MOSS 文本前端、Global / Local Decoder、Codec 与中文生成（已完成）。
4. **P5**：MOSS 声音克隆：参考音频读取、重采样、编码与 prompt codes（已完成）。
5. **P6**：声纹管理、页面精调、历史记录、AAC 导出、静态编译与资源内嵌（已完成，v1.0.0）。
6. **v1.1.0**：Kokoro 1.1-zh FP16、注音 G2P、头像资源重映射、播放进度/计时、示例按钮与播放链路优化（已完成）。

Kokoro v1.1-zh 的 `zf_/zm_` 中文音色已接入轻量注音 G2P；完整中文 G2P 仍建议后续接入 `misaki[zh]` 等价能力。

## 许可证

MIT License，详见 [`LICENSE`](LICENSE)。
