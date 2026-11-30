# Earthvo Studio Code Plan（纯 C++ 版）

## 0. 当前状态

- 当前版本：**Earthvo 1.1.0（P6 产品化完成，Kokoro 1.1-zh 增强）**
- 项目目录：`D:\Cplusplus\Earthvo`
- UI 框架：`D:\Cplusplus\Werfs`（WAML + MVVM + C++20 + Direct2D）
- 参考应用：`D:\Cplusplus\Vokonote`（WASAPI、ONNX Runtime C++、后台线程 + `onFrame` 编组）
- 模型来源：**魔搭社区 ModelScope**
- 运行时形态：**纯 C++ 桌面程序**，无 Python sidecar、无 HTTP 服务、无 WebView、无 Qt/.NET
- 已下载模型：MOSS-TTS-Nano ONNX、MOSS-Audio-Tokenizer-Nano ONNX、Kokoro-82M ONNX quantized
- 下载脚本：`python/download_models.py` 是开发期引导脚本；产品运行时不依赖 Python
- 若要求仓库本身也零 Python：在 P6 用 `tools/download_models.cpp`（WinHTTP + ModelScope REST API）替换它

---

## 1. 纯 C++ 范围定义

### 1.1 必须在 C++ 内完成

1. WAML 页面、MVVM、窗口消息循环。
2. ONNX Runtime C++ 推理。
3. 文本归一化、分句、音素转换、token 编码。
4. KV cache 管理、自回归采样、音频 token 解码。
5. WAV 读取/写入、重采样、WASAPI 播放。
6. 配置持久化、日志、模型文件校验。
7. 后台线程调度与 UI 线程编组。

产品规则：

- Kokoro 只处理英文，不提供中文音色，也不提供中文 G2P 选项。
- 中文输入统一使用 MOSS-TTS-Nano。
- 选择 Kokoro 时若检测到中文字符，提示用户切换到 MOSS，不静默降级。

### 1.2 允许的原生依赖

| 依赖 | 用途 | 形式 |
|---|---|---|
| ONNX Runtime C++ | 所有模型推理 | 静态库/动态库，复用 `Vokonote/deps/onnxruntime` 或升级 |
| SentencePiece C++ | MOSS `tokenizer.model` 编码 | 源码或静态库 |
| espeak-ng C API | Kokoro 英文 G2P fallback | C 库，C++ 通过 extern "C" 调用 |
| utf8proc 或 ICU | UTF-8/Unicode 归一化、字符过滤 | 源码或静态库 |
| nlohmann/json | 解析 `tokenizer.json`、meta、settings | header-only |
| Win32/WASAPI | 音频播放、文件对话框、进程/窗口 | 系统 API |
| `std::thread` / `std::mutex` / `std::queue` | 推理与事件队列 | 标准库 |

不使用：Python 解释器、本地 HTTP 服务、node、C#、Qt、WebView。

---

## 2. 已下载模型清单

### 2.1 MOSS-TTS-Nano ONNX

| 项目 | 值 |
|---|---|
| ModelScope ID | `openmoss/MOSS-TTS-Nano-100M-ONNX` |
| 本地目录 | `models/moss/MOSS-TTS-Nano-100M-ONNX` |
| 实际大小 | 641.4 MB |
| 主要文件 | `moss_tts_prefill.onnx`, `moss_tts_decode_step.onnx`, `moss_tts_local_decoder.onnx`, `moss_tts_local_cached_step.onnx`, `moss_tts_local_fixed_sampled_frame.onnx`, `moss_tts_global_shared.data`, `moss_tts_local_shared.data`, `tokenizer.model`, `tts_browser_onnx_meta.json` |

### 2.2 MOSS-Audio-Tokenizer-Nano ONNX

| 项目 | 值 |
|---|---|
| ModelScope ID | `openmoss/MOSS-Audio-Tokenizer-Nano-ONNX` |
| 本地目录 | `models/moss/MOSS-Audio-Tokenizer-Nano-ONNX` |
| 实际大小 | 86.4 MB |
| 主要文件 | `moss_audio_tokenizer_encode.onnx`, `moss_audio_tokenizer_encode.data`, `moss_audio_tokenizer_decode_full.onnx`, `moss_audio_tokenizer_decode_step.onnx`, `moss_audio_tokenizer_decode_shared.data`, `codec_browser_onnx_meta.json` |

### 2.3 Kokoro-82M ONNX

| 项目 | 值 |
|---|---|
| ModelScope ID | `onnx-community/Kokoro-82M-v1.0-ONNX` |
| 本地目录 | `models/kokoro/Kokoro-82M-v1.0-ONNX` |
| 实际大小 | 92.6 MB |
| 主要文件 | `onnx/model_quantized.onnx`, `tokenizer.json`, `tokenizer_config.json`, 5 个英文音色 `.bin` |

英文音色（仅英文，不做中文）：

- `af_heart`, `af_bella`, `am_adam`, `bf_alice`, `bm_george`

中文输入不使用 Kokoro，统一路由到 MOSS-TTS-Nano。

说明：`model_quantized.onnx` 约 92 MB，适合 CPU。若音质不足，可换 `onnx/model_uint8.onnx`（约 177 MB）或 `onnx/model.onnx`（约 326 MB）。

---

## 3. 已实测的 ONNX 图结构

### 3.1 Kokoro `model_quantized.onnx`

| 方向 | 名称 | Shape | 类型 |
|---|---|---|---|
| Input | `input_ids` | `[1, sequence_length]` | int64 |
| Input | `style` | `[1, 256]` | float |
| Input | `speed` | `[1]` | float |
| Output | `waveform` | `[1, num_samples]` | float |

约束：

- context length = 512，首尾各一个 pad `$`（id 0），所以有效 token 数 `<= 510`。
- 音色 `.bin` 是 float32，按 `[N, 1, 256]` 读取；`ref_s = voices[len(tokens)]`。
- 输出采样率 24 kHz。

### 3.2 MOSS TTS ONNX

`moss_tts_prefill.onnx`：

- Input：`input_ids [batch, prefill_seq, 17] int32`
- Input：`attention_mask [batch, prefill_seq] int32`
- Output：`global_hidden [batch, prefill_seq, 768] float`
- Output：`present_key_0..11 / present_value_0..11`，每个 `[batch, prefill_seq, 12, 64]`

`moss_tts_decode_step.onnx`：

- Input：`input_ids [batch, step_seq, 17] int32`
- Input：`past_valid_lengths [batch] int32`
- Input：`past_key_0..11 / past_value_0..11`
- Output：`global_hidden` + 更新后的 24 个 KV cache

`moss_tts_local_cached_step.onnx`：

- Input：`global_hidden`, `text_token_id`, `audio_token_id`, `channel_index`, `step_type`, `past_valid_lengths`, `local_past_key_0`, `local_past_value_0`
- Output：`text_logits`, `audio_logits`, `local_present_key_0`, `local_present_value_0`

`moss_tts_local_fixed_sampled_frame.onnx`：

- Input：`global_hidden`, `repetition_seen_mask`, `assistant_random_u`, `audio_random_u`
- Output：`should_continue`, `frame_token_ids`

关键常量（来自 `tts_browser_onnx_meta.json`）：

- `n_vq = 16`，`row_width = 17`
- `hidden_size = 768`
- `global_layers = 12`，`global_heads = 12`，`head_dim = 64`
- `vocab_size = 16384`
- 16 个 audio codebook，每个 1024
- `pad_token_id = 3`, `im_start = 4`, `im_end = 5`, `audio_start = 6`, `audio_end = 7`
- `audio_pad_token_id = 1024`
- 采样参数：text `temperature=1.0/top_p=1.0/top_k=50`，audio `temperature=0.8/top_p=0.95/top_k=25/repetition_penalty=1.2`

### 3.3 MOSS Audio Tokenizer ONNX

`moss_audio_tokenizer_encode.onnx`：

- Input：`waveform`, `input_lengths`
- Output：`audio_codes`, `audio_code_lengths`

`moss_audio_tokenizer_decode_full.onnx`：

- Input：`audio_codes`, `audio_code_lengths`
- Output：`audio`, `audio_lengths`

`moss_audio_tokenizer_decode_step.onnx`：

- 用于流式解码，输入输出包含 transformer/attention cache，数量较多
- MVP 先使用 `decode_full`；流式优化阶段再切到 `decode_step`

Codec 常量：

- sample rate 48 kHz
- channels = 2
- downsample rate = 3840（即 12.5 Hz token rate）
- num_quantizers = 16

---

## 4. 纯 C++ 架构

```text
Earthvo.waml
    |
    | Binding / Command
    v
EarthvoVm
    |
    | JobId / Progress / Cancel
    v
TtsJobManager
    |
    v
ITtsEngine
    |
    +-- KokoroEngine
    |     +-- KokoroTextFrontend
    |     |     +-- TextNormalizer
    |     |     +-- EspeakG2P
    |     |     +-- KokoroTokenizer
    |     +-- KokoroVoiceBank
    |     +-- OrtSession(model_quantized.onnx)
    |
    +-- MossEngine
          +-- MossTextFrontend
          |     +-- TextNormalizer
          |     +-- SentencePieceTokenizer
          +-- MossGlobalDecoder      (prefill + decode_step + KV cache)
          +-- MossLocalDecoder       (fixed_sampled_frame + cached_step)
          +-- MossCodec
          |     +-- encode (prompt audio)
          |     +-- decode_full / decode_step
          +-- OrtSession x 8

后台推理线程
    -> thread-safe event queue
    -> HostOptions.onFrame
    -> EarthvoVm::DrainResults()
    -> ObservableProperty / ObservableList
```

### 4.1 线程规则

- `Ort::Session` 由其所属引擎独占；推理串行化到一个 worker 线程，避免多 job 竞争 KV cache。
- 推理线程只生成 `TtsEvent`，加锁入队。
- UI 线程在 `onFrame` 里 `DrainResults()` 并写 ViewModel。
- WASAPI 播放线程只读音频队列，不访问 ViewModel。
- 取消用 `std::atomic<bool>` + `jobId` 检查点。

---

## 5. 目标目录结构

```text
D:\Cplusplus\Earthvo\
  CMakeLists.txt
  build.ps1
  CODE_PLAN.md
  README.md

  resources\
    Earthvo.waml
    app.rc
    app.manifest
    app.ico

  src\
    main.cpp
    EarthvoVm.h
    EarthvoVm.cpp

    engine\
      TtsTypes.h
      ITtsEngine.h
      TtsJobManager.h
      TtsJobManager.cpp
      VoiceRegistry.cpp

      kokoro\
        KokoroEngine.h
        KokoroEngine.cpp
        KokoroTextFrontend.h
        KokoroTextFrontend.cpp
        KokoroTokenizer.h
        KokoroTokenizer.cpp
        KokoroVoiceBank.h
        KokoroVoiceBank.cpp

      moss\
        MossEngine.h
        MossEngine.cpp
        MossTextFrontend.h
        MossTextFrontend.cpp
        MossGlobalDecoder.h
        MossGlobalDecoder.cpp
        MossLocalDecoder.h
        MossLocalDecoder.cpp
        MossCodec.h
        MossCodec.cpp
        MossSampler.h
        MossSampler.cpp

    ort\
      OrtSession.h
      OrtSession.cpp

    text\
      TextNormalizer.h
      TextNormalizer.cpp
      EspeakG2P.h
      EspeakG2P.cpp
      Utf8.h

    audio\
      WavReader.h
      WavReader.cpp
      WavWriter.h
      WavWriter.cpp
      AacEncoder.h
      AacEncoder.cpp
      Resampler.h
      WasapiPlayer.h
      WasapiPlayer.cpp
      WaveformCache.h

    infra\
      JsonConfig.h
      JsonConfig.cpp
      Logger.h
      Logger.cpp
      ModelValidator.h

  third_party\
    onnxruntime\
    sentencepiece\
    espeak-ng\
    utf8proc\
    nlohmann\

  tools\
    Selftest.cpp
    BackendSmokeTest.cpp
    download_models.cpp   // P6，纯 C++ ModelScope 下载器
```

---

## 6. 核心实现设计

### 6.1 `OrtSession`

参考 `Vokonote/src/onnx_model.h`，扩展为支持：

- 构造时设置 `intra_op=2~4`、`inter_op=1`。
- 持有 `Ort::Env`、`Ort::SessionOptions`、`Ort::Session`、`Ort::MemoryInfo`。
- 提供 `Run(names, values, outputNames)` 的薄封装。
- 提供 `InputShape(i)`、`OutputName(i)` 供诊断。
- 所有 session 由所属引擎在 worker 线程内创建和调用。

### 6.2 KokoroEngine

管线：

1. `TextNormalizer::Normalize(text)`：
   - 全角转半角、空白合并、标点规范。
   - 按句末标点分句。
2. `KokoroTextFrontend`：
   - 仅英文：调用 `espeak-ng` C API 得到 IPA/音素串。
   - 过滤并映射到 `tokenizer.json` 的 `model.vocab`。
   - 检测到中文字符时直接拒绝生成并提示切换到 MOSS。
3. `KokoroTokenizer::Encode`：
   - 解析 `tokenizer.json` 的 vocab。
   - 首尾加 `$` / id 0。
   - 断言 token 数 `<= 512`。
4. `KokoroVoiceBank::GetStyle(voice, tokenCount)`：
   - 读取 `.bin` 为 float32。
   - reshape `[N, 1, 256]`。
   - 取第 `tokenCount` 行。
5. `OrtSession::Run`：
   - `input_ids int64 [1,T]`
   - `style float [1,256]`
   - `speed float [1]`
   - 输出 `waveform float [1,N]`
6. 写入 `TtsChunk { pcm, sampleRate=24000, channels=1 }`。

验收重点：英文句子可稳定生成；voice/speed 生效；长文本分句后拼接无爆音。

### 6.3 MossEngine

MVP 采用非流式 `decode_full`，先保证正确；再做 `decode_step` 流式优化。

管线：

1. `MossTextFrontend`：
   - C++ 文本归一化：数字、缩写、全半角、空白、标点。
   - `sentencepiece::SentencePieceProcessor` 加载 `tokenizer.model`。
   - 按 meta 的 `row_width=17` 组装 `input_ids [1, seq, 17]`。
2. `MossGlobalDecoder`：
   - 运行 `prefill`，得到 `global_hidden` 与 12 层 KV cache。
   - 循环调用 `decode_step`，传入 `past_valid_lengths` 与更新后的 KV。
3. `MossLocalDecoder`：
   - `local_fixed_sampled_frame` 决定 `should_continue` 并产出 `frame_token_ids`。
   - `local_cached_step` 产出 `text_logits` / `audio_logits`。
   - `MossSampler` 按 meta 中的 temperature/top-p/top-k/repetition penalty 采样。
4. 音频 token 累积：
   - 16 个 RVQ codebook，每个 1024。
   - `audio_end_token_id=7` 或达到最大帧数时停止。
5. `MossCodec`：
   - 初始版本：`decode_full(audio_codes, audio_code_lengths)`。
   - 输出 `audio [1, N, 2]` 48 kHz stereo。
6. 分块写入音频队列和临时 WAV。

### 6.4 声音克隆（参考音频）

1. `WavReader` 支持 PCM16 / PCM24 / PCM32 / float32。
2. `Resampler` 统一到 48 kHz stereo。
3. `MossCodec::Encode(waveform, input_lengths)` 得到 `audio_codes`。
4. 把 prompt audio codes 作为 prefix 插入自回归输入。
5. UI 要求用户确认拥有参考音频使用权。

### 6.5 配置与模型校验

`settings.json` 保存：

- `modelRoot`
- `kokoroModelPath`
- `mossTtsModelPath`
- `mossCodecModelPath`
- `defaultEngine`
- `defaultVoice`
- `speed`
- `ortIntraThreads`
- `maxFrames`
- `exportFormat`：`wav` 或 `aac`
- `aacBitrateKbps`：128 / 192 / 256

启动时校验：

- 关键 ONNX 与 `.data` 文件存在且大小大于 0。
- `tokenizer.model` / `tokenizer.json` 可解析。
- 音色 `.bin` 文件大小能被 `256 * sizeof(float)` 整除。

### 6.6 音频导出：WAV 与 AAC

导出格式固定提供两种：

| 格式 | 容器/编码 | 用途 | 说明 |
|---|---|---|---|
| WAV | PCM16 或 float32 | 无损母版、后期编辑 | 默认格式 |
| AAC | AAC-LC `.m4a`，可选 ADTS `.aac` | 分享、播放、体积更小 | 有损，默认 192 kbps |

纯 C++ 实现选择 **Windows Media Foundation AAC Encoder**：

- 不引入 FFmpeg DLL，系统自带，符合 Windows-only 框架定位。
- 使用 `IMFSinkWriter` 写入 `.m4a`（MP4 容器 + AAC-LC）。
- 输入为内部 float PCM，先转 PCM16；必要时重采样到 48 kHz。
- Kokoro 24 kHz 先尝试直接编码；若编码器拒绝，则统一重采样到 48 kHz。
- 码率默认 192 kbps，可在设置页调整为 128 / 192 / 256 kbps。

新增模块：

- `src/audio/AacEncoder.h`
- `src/audio/AacEncoder.cpp`

接口约定：

```cpp
class AacEncoder {
public:
    bool Initialize(int sampleRate, int channels, int bitrateKbps);
    bool EncodePcm16(const std::vector<int16_t>& pcm, bool flush);
    bool Finalize();
};
```

导出流程：

```text
TtsChunk(float PCM)
  -> WavWriter              // WAV 路径
  -> Resampler + PCM16 转换
  -> AacEncoder (MF)        // AAC 路径
  -> .wav / .m4a
```

UI 上提供 WAV / AAC 切换；WAV 是母版，AAC 是分享格式。

---

## 7. 开发阶段

### P0：模型与图结构确认

- [x] 从 ModelScope 下载三组模型。
- [x] 检查文件完整性。
- [x] 实测 Kokoro 输入输出。
- [x] 实测 MOSS 各 ONNX 图输入输出。
- [x] 读取 meta 常量。
- [ ] 跑一次 CPU 基准，记录延迟和内存。

### P1：工程骨架与原生基础设施

- [x] 建 CMake 工程，配置 `WUI_ROOT`（另加 `ORT_ROOT` / `ESPEAK_ROOT`）。
- [x] 移植 `Vokonote` 的 `OnnxModel` 思路为 `OrtSession`。
- [x] 建 `Earthvo.waml` 单 Page 布局。
- [x] 建 `EarthvoVm` + 后端事件队列（`TtsJobManager`，UI 线程 `Drain()`）。
- [x] 实现 `WavReader` / `WavWriter` / `Resampler`。
- [ ] 实现 `AacEncoder`（MF，P6；UI 已给出明确提示）。
- [x] 实现 `WasapiPlayer`（共享模式，自动转换采样率/声道）。
- [x] 加 `--selftest`：WAML 编译 + WAV 回读 + 真实 Kokoro 推理 + WASAPI 播放（`BackendSmokeTest`）。

验收：`Earthvo.exe --selftest` 与 `BackendSmokeTest.exe` 通过，能合成并播放英文语音、导出 `.wav`；`.m4a` 待 P6。

### P2：Kokoro 纯 C++ 英文链路

- [x] 解析 `tokenizer.json` vocab（无第三方 JSON 依赖）。
- [x] 实现 `KokoroVoiceBank`（按 token 数取 `[1,256]` style）。
- [x] 动态加载 espeak-ng.dll 做英文 G2P（IPA 与 Kokoro 音素表兼容）。
- [x] 实现文本分句与 token 映射（`TextNormalizer` + `KokoroTextFrontend`）。
- [x] `KokoroEngine` 调用 ORT 输出 waveform（24 kHz mono）。
- [x] UI 可选 `af_heart/af_bella/am_adam/bf_alice/bm_george`（ListBox `SelectedIndex` 双向绑定）。
- [x] speed 参数生效（作为 ORT `speed` 输入）。

验收：英文短句可生成、播放、导出 WAV（实测 2.52 s 音频，RTF ≈ 0.56）；AAC 待 P6。

### P3：MOSS 文本前端与 Global Decoder

- [x] 文本前端：`tools/export_spm_vocab.py` 从 `tokenizer.model` 导出词表，`MossTokenizer` 在 C++ 内做 BPE（无需 Python/SentencePiece 运行库；与 Python 输出逐 token 一致）。
- [x] 实现 C++ 文本归一化与分块（`MossTextFrontend`，75-token 预算）。
- [x] 组装 `input_ids [1, seq, 17]` 与 `attention_mask`（内置音色 prompt codes 作为前缀）。
- [x] 运行 `prefill`，管理 12 层 KV cache。
- [x] 实现 `decode_step` 与 `past_valid_lengths` 更新（`MossGlobalDecoder`）。
- [ ] `decode_step` 自回归循环与最大步数/取消检查（P4 接入时完成）。

验收：能稳定产出 `global_hidden` 与合法 audio token 序列。

### P4：MOSS Local Decoder + Codec

- [x] 实现 `local_fixed_sampled_frame` 调用（默认 fixed 采样模式，采样在 ONNX 图内完成）。
- [x] 实现 `local_cached_step` 调用与 local KV cache（full 模式）。
- [x] 实现 `MossSampler`（temperature / top-k / top-p / repetition penalty）。
- [x] 实现 `MossCodec::DecodeFull`。
- [x] 输出 48 kHz stereo PCM。
- [x] 接入播放队列和 WAV 导出；AAC 仍待 P6。

验收：`MossSmokeTest.exe` 中文短句生成 5.84 s / 48 kHz stereo WAV（RTF ≈ 3.5，CPU 原型）；无 KV cache 越界；`should_continue` 正常终止，无采样死循环。

### P5：MOSS 声音克隆

- [x] `WavReader` 读参考音频。
- [x] 重采样到 48 kHz stereo。
- [x] `MossCodec::Encode`。
- [x] prompt codes 插入生成流程。
- [x] UI 参考音频选择、校验、授权确认。
- [x] 长文本分块共享同一 prompt codes。

验收：`MossSmokeTest.exe` 使用 `sample/clone_reference.wav`（5 秒）得到 62 帧 × 16 RVQ prompt codes，克隆请求 prefill rows=147，声纹库 JSON 回读 1 条，并生成 `sample/clone_output.wav` 克隆样本；同一参考音频下多段文本共用同一份 prompt codes；取消检查点覆盖读取、准备和编码阶段。

### P6：产品化

- [x] 克隆声纹管理：分析、保存、选用、持久化到 `voiceprints/voiceprints.json`。
- [x] 页面还原精调：头像 SVG、列表命中、滚动位置、进度/路径提示、布局间距。
- [x] 历史记录：最近生成列表与导出路径提示。
- [x] 导出：WAV / AAC-LC `.m4a`，输出到 `outputs/`，文件带时间戳。
- [x] Release 静态编译选项：`/MT` CRT、vcpkg 静态 ORT、静态 espeak-ng、独立 `build-static/` 目录。
- [x] 资源内嵌：WAML、SVG 头像、中文 G2P 表进入 EXE 资源。
- [x] 模型与运行时依赖：`models/` 不入库；动态版 DLL 放 exe 同级，静态版只保留 `models/`。

验收：`build.ps1` 动态版与 `build.ps1 -Static` 静态版均编译通过；`BackendSmokeTest.exe` / `MossSmokeTest.exe` PASS；静态版 exe 同级无 `onnxruntime.dll` / `espeak-ng.dll`。

### P7：MOSS 与播放增强

Kokoro 中文不在开发范围内。

- [ ] MOSS `decode_step` 流式 codec 替代 `decode_full`。
- [ ] ORT session 预热与模型缓存。
- [ ] 生成时边合成边播放。

---

## 8. UI 草案

```text
[Engine: MOSS/Kokoro] [Voice] [Lang] [Speed] [Settings]

+-- Text ----------------------------------+-- Waveform ---------------+-- History --------+
| 输入文本                                 | [ChartStream 波形]        | 记录列表           |
|                                          | [Play][Pause][Stop]      |                    |
| [Prompt Audio]  // MOSS only             | 00:00 / 00:08            |                    |
| [Generate] [Cancel]                      | [Export WAV]             |                    |
+------------------------------------------+--------------------------+--------------------+

Status: Model ready | Engine: moss | Threads: 4 | Job: running 42% | Error: -
```

样式复用 `Vokonote.waml` 的 `CardStyle`、`PrimaryButton`、`GhostButton`、`ProgressRing`、`ProgressBar`、`ListBox ItemTemplate`。

---

## 9. 风险与应对

| 风险 | 影响 | 应对 |
|---|---|---|
| MOSS 自回归链路复杂 | P3/P4 工作量大 | 先 decode_full，不追求首版流式 |
| C++ 文本归一化不完整 | 数字/缩写读法错误 | 先覆盖常见中文数字、标点、英文缩写，配置表可扩展 |
| Kokoro `zf_/zm_` 音色 | 当前 ONNX tokenizer 缺少中文音素，中文 G2P 无法正确落盘 | 列表中隐藏 `zf_/zm_`；Kokoro 对外仅提供英文音色，中文生成使用 MOSS |
| espeak-ng 音素与 Kokoro vocab 不完全一致 | 英文发音异常 | 建立 phoneme map 和单测集 |
| 音色 `.bin` 索引越界 | 崩溃 | 读取时校验 entryCount 与 tokenCount |
| KV cache 形状错误 | 推理失败 | 按外部 meta 生成 tensor 名，不硬编码到业务逻辑 |
| 内存占用高 | 长文本失败 | 分句、分块、流式写 WAV |
| 模型 License | 发布风险 | 打包前复核 ModelScope 仓库 LICENSE |

---

## 10. 下一步

建议按这个顺序开工：

1. 建 CMake 工程 + `OrtSession` + `WavReader/WavWriter/AacEncoder` + `WasapiPlayer`。
2. 做 Kokoro 英文纯 C++ MVP，先得到可听结果。
3. 再做 MOSS 的 `prefill -> decode_step -> local decoder -> codec decode_full`。
4. 最后做声音克隆、设置、历史和 C++ 下载器。

这样每个阶段都有明确产物：

- P1：能播放测试音的 Werfs 壳。
- P2：英文 TTS 可用。
- P3/P4：中文 TTS 可用。
- P5：声音克隆可用。
- P6：完整产品形态。
