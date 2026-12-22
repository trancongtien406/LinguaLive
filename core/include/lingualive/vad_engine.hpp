#pragma once

#include <cstddef>
#include <cstdint>
#include <mutex>
#include <string>
#include <vector>

struct whisper_vad_context;

namespace lingualive {

/**
 * Streaming Voice Activity Detection & Adaptive Endpointing Engine.
 * Uses real Silero VAD natively via whisper.cpp GGML (whisper_vad_detect_speech_no_reset)
 * with an energy/ZCR fallback ONLY if no Silero VAD model file has been loaded yet.
 */
class VadEngine {
public:
    struct FrameResult {
        float speech_prob = 0.0f;
        bool is_speech = false;
        bool speech_started = false;
        bool speech_ended = false;
    };

    VadEngine() = default;
    ~VadEngine();

    VadEngine(const VadEngine&) = delete;
    VadEngine& operator=(const VadEngine&) = delete;

    bool load_model(const std::string& ggml_silero_path, int32_t n_threads = 1, std::string* err = nullptr);
    void unload();
    bool is_model_loaded() const noexcept;

    // Process a 512-sample (32 ms @ 16 kHz) mono float32 frame
    FrameResult process_frame_16k(const float* samples_512, size_t n_samples);

    void reset_utterance();
    void set_threshold(float speech_threshold, int32_t min_silence_ms = 550);

private:
    mutable std::mutex mu_;
    whisper_vad_context* vctx_ = nullptr;
    float threshold_ = 0.35f;
    int32_t min_silence_frames_ = 10; // ~320 ms at 32 ms/frame for low-latency endpointing
    int32_t min_speech_frames_ = 2;   // ~64 ms
    bool in_speech_ = false;
    int32_t speech_frames_ = 0;
    int32_t silence_frames_ = 0;
};

} // namespace lingualive
