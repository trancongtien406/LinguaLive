#include "lingualive/dsp_pipeline.hpp"

#include <algorithm>
#include <cmath>

namespace lingualive {

AudioDspPipeline::AudioDspPipeline(const Config& cfg)
    : cfg_(cfg),
      aec_weights_(cfg.aec_filter_taps, 0.0f),
      ref_delay_line_(cfg.aec_filter_taps, 0.0f) {
    ref_queue_.reserve(16000);
}

void AudioDspPipeline::reset() {
    std::fill(aec_weights_.begin(), aec_weights_.end(), 0.0f);
    std::fill(ref_delay_line_.begin(), ref_delay_line_.end(), 0.0f);
    ref_queue_.clear();
    ref_read_pos_ = 0;
    hp_prev_in_ = 0.0f;
    hp_prev_out_ = 0.0f;
    noise_floor_rms_ = 0.005f;
    current_gain_ = 1.0f;
    last_rms_ = 0.0f;
    echo_detected_ = false;
}

void AudioDspPipeline::feed_playback_reference(const float* ref_16k, size_t n_samples) {
    if (!ref_16k || n_samples == 0) return;
    // Keep at most 2 seconds of reference buffered to prevent unbounded growth
    if (ref_queue_.size() > 32000) {
        ref_queue_.erase(ref_queue_.begin(), ref_queue_.begin() + 16000);
        ref_read_pos_ = 0;
    }
    ref_queue_.insert(ref_queue_.end(), ref_16k, ref_16k + n_samples);
}

void AudioDspPipeline::process_capture(float* mic_16k, size_t n_samples) {
    if (!mic_16k || n_samples == 0) return;

    // 1. High-pass filter (~80 Hz) to remove DC offset & table rumble
    const float hp_alpha = 0.968f;
    for (size_t i = 0; i < n_samples; ++i) {
        const float x = mic_16k[i];
        const float y = hp_alpha * (hp_prev_out_ + x - hp_prev_in_);
        hp_prev_in_ = x;
        hp_prev_out_ = y;
        mic_16k[i] = y;
    }

    // 2. Adaptive NLMS Acoustic Echo Cancellation (only if native AEC is NOT active)
    echo_detected_ = false;
    if (cfg_.enable_aec && !cfg_.native_aec_active && ref_read_pos_ < ref_queue_.size()) {
        const size_t taps = aec_weights_.size();
        const float mu = 0.25f;
        const float eps = 1e-4f;
        double ref_energy_sum = 0.0;

        for (size_t i = 0; i < n_samples; ++i) {
            const float ref_sample = (ref_read_pos_ < ref_queue_.size()) ? ref_queue_[ref_read_pos_++] : 0.0f;
            ref_energy_sum += static_cast<double>(ref_sample) * ref_sample;

            // Shift delay line
            for (size_t k = taps - 1; k > 0; --k) {
                ref_delay_line_[k] = ref_delay_line_[k - 1];
            }
            ref_delay_line_[0] = ref_sample;

            // Predicted echo y_hat = w^T * x
            float y_hat = 0.0f;
            float norm = eps;
            for (size_t k = 0; k < taps; ++k) {
                y_hat += aec_weights_[k] * ref_delay_line_[k];
                norm += ref_delay_line_[k] * ref_delay_line_[k];
            }

            // Residual error e = mic - y_hat
            const float err = mic_16k[i] - y_hat;
            mic_16k[i] = err;

            // Update NLMS filter weights only when far-end has energy
            if (norm > 5e-4f) {
                const float step = (mu * err) / norm;
                for (size_t k = 0; k < taps; ++k) {
                    aec_weights_[k] += step * ref_delay_line_[k];
                    aec_weights_[k] = std::clamp(aec_weights_[k], -2.0f, 2.0f);
                }
            }
        }

        const float ref_rms = std::sqrt(static_cast<float>(ref_energy_sum / static_cast<double>(n_samples)));
        if (ref_rms > 0.01f) {
            echo_detected_ = true;
        }

        // Compact consumed reference queue
        if (ref_read_pos_ >= 4096) {
            ref_queue_.erase(ref_queue_.begin(), ref_queue_.begin() + static_cast<std::ptrdiff_t>(ref_read_pos_));
            ref_read_pos_ = 0;
        }
    }

    // Measure frame RMS
    double sum_sq = 0.0;
    for (size_t i = 0; i < n_samples; ++i) {
        sum_sq += static_cast<double>(mic_16k[i]) * mic_16k[i];
    }
    const float frame_rms = std::sqrt(static_cast<float>(sum_sq / static_cast<double>(n_samples)));

    // 3. Gentle Noise Suppression (only softly attenuate true background hum; never chop tonal speech)
    if (cfg_.enable_ns) {
        if (frame_rms < noise_floor_rms_ * 1.15f) {
            noise_floor_rms_ = 0.95f * noise_floor_rms_ + 0.05f * frame_rms;
        }
        noise_floor_rms_ = std::clamp(noise_floor_rms_, 0.0005f, 0.015f);

        if (frame_rms < noise_floor_rms_ * 1.2f && frame_rms < 0.008f) {
            for (size_t i = 0; i < n_samples; ++i) {
                mic_16k[i] *= 0.5f;
            }
        }
    }

    // 4. Automatic Gain Control (AGC2-style target RMS + smooth gain + tanh soft limiter)
    if (cfg_.enable_agc && frame_rms > noise_floor_rms_ * 1.5f) {
        const float desired_gain = std::clamp(cfg_.target_rms / (frame_rms + 1e-5f), 0.25f, cfg_.max_gain);
        const float coeff = (desired_gain < current_gain_) ? 0.3f : 0.05f; // fast attack, slow release
        current_gain_ = current_gain_ * (1.0f - coeff) + desired_gain * coeff;
    }

    double post_sq = 0.0;
    for (size_t i = 0; i < n_samples; ++i) {
        float s = mic_16k[i] * current_gain_;
        // Soft limiter to prevent clipping
        if (std::fabs(s) > 0.9f) {
            s = std::tanh(s);
        }
        mic_16k[i] = s;
        post_sq += static_cast<double>(s) * s;
    }
    last_rms_ = std::sqrt(static_cast<float>(post_sq / static_cast<double>(n_samples)));
}

} // namespace lingualive
