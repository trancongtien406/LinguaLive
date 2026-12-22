# LinguaLive — Architecture Documentation

## 1. Core Architectural Guarantees
- **100% On-device, Local-first, Offline-first, Zero Backend, Zero Server (no localhost HTTP), Zero API Keys.**
- **Single Shared C++20 AI Core (`core/`)** compiled into `liblingualive_core` (static + shared) and consumed identically by:
  - **Application A — Swift Native (`apps/swift-ios`)** via `CLinguaLive` C ABI module.
  - **Application B — Flutter (`apps/flutter`)** via `bindings/dart` (`lingualive_ffi`) Dart FFI package.
- **Unified GGML Runtime**: `llama.cpp`, `whisper.cpp` (including native GGML Silero VAD), and `omnivoice.cpp` are compiled against a single shared `ggml` library (`GGML_MAX_NAME=128`, Metal on Apple platforms, Vulkan/CPU elsewhere) — eliminating duplicate symbol conflicts and keeping the entire shared library to **13 MB**.

## 2. Always-On Full-Duplex Audio Pipeline
```text
Native Mic (AVAudioEngine / Oboe)
  → Lock-free SPSC AudioRingBuffer (wait-free, zero RT allocations)
  → AudioResampler (48k/44.1k/24k → 16k mono float32)
  → AudioDspPipeline (High-pass → Adaptive NLMS AEC [bypassed if native AEC active] → NS → AGC)
  → Silero VAD (whisper_vad_detect_speech_no_reset streaming LSTM) + 500ms pre-roll
  → Incremental Partial STT + Final STT (whisper.cpp)
  → Bidirectional Translation (HY-MT1.5 / Qwen3.5)
  → Conversation Event Detector → Smart Reply (Qwen3.5 + SQLite FTS5)
  → User-confirmed TTS (omnivoice.cpp default or cached RVQ personal voice)
  → Playback reference loop back to AEC
```

## 3. Independent Pipeline State Machine
Session state (`UNINITIALIZED .. ERROR`) is decoupled from the 5 independent pipeline states (`Audio`, `STT`, `Translation`, `LLM`, `TTS`). Microphone listening **never stops** while translation, LLM reply generation, or TTS playback is running. Barge-in immediately cancels/ducks TTS when new speech starts.

## 4. Scheduler & 4 GB RAM Strategy
- Priority queue: `CRITICAL (Audio/AEC/VAD)` > `HIGHEST (STT)` > `HIGH (Translation/User TTS)` > `NORMAL (Smart Reply)` > `LOW` > `IDLE`.
- On 4 GB RAM devices (`allow_low_ram_swapping = true`), VAD + STT stay resident (~150 MB), while heavy LLM and TTS models swap sequentially under the memory budget.
- Thermal throttling reduces inference thread counts when `ll_set_thermal_state(>= 2)` is reported by the OS.

## 5. Security & Privacy
- Zero default telemetry or network calls during offline operation.
- Raw audio is **not saved** by default.
- Voice profiles require explicit `user_consent_confirmed = true`, are stored locally as `.llvr` RVQ tokens in a dedicated SQLite table independent of conversation history, and partner speech is never auto-cloned.
- Untrusted transcripts and knowledge documents are fenced inside XML tags (`<utterance>`, `<knowledge>`) in prompts to resist prompt injection.
