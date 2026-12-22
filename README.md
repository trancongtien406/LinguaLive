# LinguaLive Community

**100% On-device, Offline-first, Zero-Backend Real-Time AI Interpreter & Conversation Copilot.**

LinguaLive enables two people who do not share a language to hold a natural, always-on conversation — without pressing a microphone button after every sentence, without cloud APIs, without localhost servers, and without API keys.

## Architecture Highlights
- **Shared C++20 AI Core (`core/`)**: Unified `ggml` runtime linking `whisper.cpp` (multilingual STT + native Silero VAD), `llama.cpp` (`Qwen3.5-0.8B Q4_K_M` Conversation Copilot & `HY-MT1.5-1.8B Q4_K_M` Translation), `omnivoice.cpp` (multilingual TTS + zero-shot cross-lingual voice cloning), adaptive NLMS AEC / NS / AGC DSP, priority inference scheduler, and SQLite3 FTS5 local storage.
- **Application A — Swift Native (`apps/swift-ios`)**: Native SwiftUI reference implementation with all 27 screens, `AVAudioEngine` (`VoiceProcessingIO`), and direct C ABI integration (`CLinguaLive`).
- **Application B — Flutter (`apps/flutter`)**: Cross-platform Flutter + Bloc app with all 27 screens and Dart FFI bindings (`bindings/dart`) to the exact same `liblingualive_core` binary.

## Quick Start

### 1. Fetch Native Runtimes
```bash
./scripts/fetch_runtimes.sh
```

### 2. Build Shared C++20 Core & Run Core Tests
```bash
./scripts/build_core.sh
```

### 3. Download Models (One-Time, Then Run 100% Offline)
```bash
# Core + TTS stack (~1.25 GB): Silero VAD + Whisper Base Q5_1 + Qwen3.5-0.8B Q4 + OmniVoice Q4
./scripts/download_models.sh models/weights tts

# Full stack (adds dedicated HY-MT1.5-1.8B Q4 translation model)
./scripts/download_models.sh models/weights full
```

### 4. Run Real-Model On-Device Benchmark
```bash
./build/core/lingualive_bench \
  --vad models/weights/ggml-silero-v6.2.0.bin \
  --stt models/weights/ggml-base-q5_1.bin \
  --llm models/weights/Qwen3.5-0.8B-Q4_K_M.gguf \
  --tts-base models/weights/omnivoice-base-Q4_K_M.gguf \
  --tts-codec models/weights/omnivoice-tokenizer-Q4_K_M.gguf \
  --wav-out benchmarks/tts/sample_en.wav
```

### 5. Run Swift Native & Flutter Test Suites
```bash
# Swift Native (links real liblingualive_core.dylib via C ABI)
cd apps/swift-ios && swift test

# Flutter (links real liblingualive_core.dylib via Dart FFI)
cd apps/flutter && flutter pub get && flutter test && flutter analyze
```

## Documentation
- [Architecture Documentation](docs/ARCHITECTURE.md)
- [Native C ABI Reference](docs/NATIVE_API.md)
- [27-Screen Design Specification](design/specifications/screens.md)
- [Verified Benchmark Report](benchmarks/BENCHMARK_REPORT.md)
- [Verified Limitations & Physical Device Testing](docs/VERIFIED_LIMITATIONS.md)

## License
Apache-2.0 for LinguaLive source code. See `models/manifests/catalog.json` for per-model license metadata.
