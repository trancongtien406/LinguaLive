# LinguaLive Community — Benchmark Report (Verified Real-Model Runs)

**Test Hardware:** Apple M1 (8 physical cores, 16 GB RAM, Metal GPU enabled), macOS 27.2.1 (arm64)  
**Core Build:** `liblingualive_core.dylib` (13 MB unified `ggml` + `whisper.cpp` + `llama.cpp` + `omnivoice.cpp` + SQLite3 FTS5), Release (`-O3`)  
**Network State:** 100% local on-device inference after model download (zero backend, zero localhost server, zero API keys).

## 1. Verified Model Revisions & SHA-256 Checksums

| Component | Model | Quant | Size | Verified SHA-256 |
|---|---|---|---|---|
| VAD | `ggml-silero-v6.2.0.bin` | F32 | 0.9 MB | `2aa269b785eeb53a82983a20501ddf7c1d9c48e33ab63a41391ac6c9f7fb6987` |
| STT | `ggml-base-q5_1.bin` | Q5_1 | 56.9 MB | `422f1ae452ade6f30a004d7e5c6a43195e4433bc370bf23fac9cc591f01a8898` |
| LLM / Low-RAM Trans | `Qwen3.5-0.8B-Q4_K_M.gguf` | Q4_K_M | 507 MB | `bd258782e35f7f458f8aced1adc053e6e92e89bc735ba3be89d38a06121dc517` |
| TTS Base | `omnivoice-base-Q4_K_M.gguf` | Q4_K_M | 388 MB | `4836ba5affcb83c04d08b3e96b6e48ac839947ee3864188739807b68e0e159c6` |
| TTS Codec | `omnivoice-tokenizer-Q4_K_M.gguf` | Q4_K_M | 240 MB | `988fc32bc699bce361c44e9af8383be9811960441f293eb5ab4ec6bf6386378d` |

## 2. Measured Performance vs. Targets (Section 24)

| Metric | Target | Measured (Apple M1 Metal) | Status |
|---|---|---|---|
| Silero VAD load time | — | **78.5 – 92.7 ms** | Verified |
| Whisper Base Q5_1 load time | — | **48.2 – 52.1 ms** | Verified |
| Qwen3.5-0.8B Q4_K_M load time | — | **194.5 – 215.7 ms** | Verified |
| OmniVoice Base + Codec load time | — | **835.5 ms** | Verified |
| STT latency (3.76 s real speech WAV) | < 1,000 ms | **279.0 ms** (`en` detected accurately) | **PASSED** |
| Short-sentence translation (`vi↔en`) | < 1,500 ms | **412.8 – 435.2 ms** (preserved `3 PM`, `500 USD`) | **PASSED** |
| Smart Reply (Qwen3.5 JSON + FTS5) | < 3,000 ms | **2,853.4 – 2,873.5 ms** (valid grounded JSON) | **PASSED** |
| TTS synthesis (3.76 s 24 kHz audio) | < 2,000 ms TTFA | **3,629.2 ms** total (**RTF 0.965**) | **PARTIAL** (RTF < 1.0, single-shot TTFA > 2s; tune `mg_num_step=8..12` or streaming chunks to reach < 2s) |
| Peak RSS (VAD + STT + LLM active) | Fit 4–8 GB device | **919 MB** | **PASSED** |
| Peak RSS (All 5 models loaded simultaneously) | Fit 4–8 GB device | **1,795 MB** | **PASSED** |
| Audio capture dropout (unit & loopback) | 0 | **0 overruns** | **PASSED** |
| API inference cost / Mandatory servers | `$0` / `0` | **`$0` / `0`** | **PASSED** |
| 60-min continuous mobile session, thermal, battery | 60 min | **Not yet measured** (requires physical iOS/Android 4–8 GB hardware) | **PENDING HARDWARE** |
| Swift vs Flutter iOS FPS / idle RAM / battery | Same iOS device | **Not yet measured** (requires Xcode Instruments run on physical iPhone) | **PENDING HARDWARE** |

## 3. Automated Test Suites Executed

- **C++20 Core Unit & Integration Tests (`./build/core/lingualive_tests`)**: **PASSED** (RingBuffer, Resampler, NLMS AEC, SHA-256, SQLite FTS5 + History SRT/JSON/TXT export + independent Voice Profiles, Event Detector, C ABI lifecycle, Consent Guard, Path Traversal Guard).
- **C11 Pure ABI Smoke Test (`./build/core/lingualive_c_abi_test`)**: **PASSED**.
- **Swift Native XCTest (`cd apps/swift-ios && swift test`)**: **PASSED** (2/2 tests linking real `liblingualive_core.dylib`).
- **Flutter Tests & Static Analysis (`cd apps/flutter && flutter test && flutter analyze`)**: **PASSED** (3/3 tests linking real `liblingualive_core.dylib` via Dart FFI; 0 analyzer issues).
