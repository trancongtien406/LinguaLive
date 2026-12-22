# LinguaLive — Verified Limitations & Hardware Testing Checklist

1. **OmniVoice Single-Shot TTFA vs. 2.0 s Target**: On Apple M1 (Metal), `omnivoice-base-Q4_K_M` + `omnivoice-tokenizer-Q4_K_M` achieved RTF **0.965** (3.63 s for 3.76 s of 24 kHz speech at `mg_num_step=16`), which is faster than real-time overall but above the 2.0 s first-audio target for a full sentence. Reducing `mg_num_step` to 8–12 or enabling sentence-clause streaming is recommended for low-latency mobile tuning.
2. **OmniVoice Weights License**: Pretrained OmniVoice weights (`k2-fsa/OmniVoice` / `Serveurperso/OmniVoice-GGUF`) carry `CC-BY-NC-4.0`. Commercial distribution requires either licensing clearance or swapping in a permissively licensed multilingual TTS/voice-cloning model via the Model Manager.
3. **Physical Mobile Device Tests Pending**:
   - Real-world 4 GB RAM iPhone/Android memory pressure & OOM stress tests.
   - 60-minute continuous conversation thermal throttling and battery drain profiling (Xcode Instruments / Android Profiler).
   - Bluetooth headset (HFP/SCO vs A2DP) and phone-call audio interruption recovery on physical iOS/Android hardware.
   - Head-to-head Swift vs. Flutter FPS, cold-start, and framework idle RAM benchmark on the same physical iOS device.
   - Subjective cross-lingual voice similarity (MOS) across Vietnamese Northern/Central/Southern accents → English/Korean/Japanese/Chinese.
4. **Simultaneous Overlapping Speech**: Single-microphone capture cannot perfectly separate two people talking simultaneously; the engine prioritizes barge-in and clear turn-taking without claiming source separation.
