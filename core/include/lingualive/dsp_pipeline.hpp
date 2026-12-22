#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace lingualive {

/**
 * Always-on Audio DSP Pipeline:
 * - Adaptive NLMS Acoustic Echo Cancellation (AEC) using playback reference.
 *   Automatically bypassed when OS native AEC (iOS VoiceProcessingIO / Android AcousticEchoCanceler)
 *   is active so audio is never double-processed.
 * - Noise Suppression (high-pass DC filter + adaptive noise floor attenuation).
 * - Automatic Gain Control (RMS target loudness + smooth attack/release + soft limiter).
 */
class AudioDspPipeline {
public:
    struct Config {
        int32_t sample_rate = 16000;
        bool native_aec_active = false;
        bool enable_aec = true;
        bool enable_ns = true;
        bool enable_agc = true;
        float target_rms = 0.08f;
        float max_gain = 6.0f;
        size_t aec_filter_taps = 256; // 16 ms @ 16 kHz
    };

    AudioDspPipeline() : AudioDspPipeline(Config{}) {}
    explicit AudioDspPipeline(const Config& cfg);

    void set_native_aec_active(bool active) noexcept { cfg_.native_aec_active = active; }
    bool native_aec_active() const noexcept { return cfg_.native_aec_active; }

    // Feed far-end playback reference (16 kHz mono float) from TTS output
    void feed_playback_reference(const float* ref_16k, size_t n_samples);

    // Process near-end microphone frame in-place (16 kHz mono float)
    void process_capture(float* mic_16k, size_t n_samples);

    // Returns true if strong playback echo was detected and cancelled in the last frame
    bool echo_detected_last_frame() const noexcept { return echo_detected_; }

    // Returns measured residual energy after AEC for barge-in & diagnostics
    float last_rms() const noexcept { return last_rms_; }

    void reset();

private:
    Config cfg_;
    std::vector<float> aec_weights_;
    std::vector<float> ref_delay_line_;
    std::vector<float> ref_queue_;
    size_t ref_read_pos_ = 0;

    // High-pass filter state (80 Hz DC / rumble removal)
    float hp_prev_in_ = 0.0f;
    float hp_prev_out_ = 0.0f;

    // Adaptive noise floor & AGC state
    float noise_floor_rms_ = 0.005f;
    float current_gain_ = 1.0f;
    float last_rms_ = 0.0f;
    bool echo_detected_ = false;
};

} // namespace lingualive
