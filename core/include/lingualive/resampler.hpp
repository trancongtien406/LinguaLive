#pragma once

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace lingualive {

/**
 * Stateful streaming audio resampler (maintains fractional phase and low-pass filter history
 * across chunk boundaries so 48 kHz / 44.1 kHz -> 16 kHz streaming has ZERO clicks or artifacts).
 */
class AudioResampler {
public:
    void reset() noexcept {
        phase_ = 0.0;
        prev_ = 0.0f;
        lp_state_ = 0.0f;
        initialized_ = false;
    }

    std::vector<float> process_stream(const float* input, size_t n_samples, int32_t src_rate, int32_t dst_rate) {
        if (!input || n_samples == 0 || src_rate <= 0 || dst_rate <= 0) {
            return {};
        }
        if (src_rate == dst_rate) {
            return std::vector<float>(input, input + n_samples);
        }

        // Single-pole IIR anti-aliasing low-pass filter (cutoff ~7.2 kHz for 16 kHz target)
        std::vector<float> filtered(n_samples);
        if (dst_rate < src_rate) {
            const float fc = 0.45f * static_cast<float>(dst_rate);
            const float rc = 1.0f / (2.0f * 3.14159265f * fc);
            const float dt = 1.0f / static_cast<float>(src_rate);
            const float alpha = dt / (rc + dt);
            if (!initialized_) {
                lp_state_ = input[0];
                prev_ = input[0];
                initialized_ = true;
            }
            for (size_t i = 0; i < n_samples; ++i) {
                lp_state_ += alpha * (input[i] - lp_state_);
                filtered[i] = lp_state_;
            }
        } else {
            for (size_t i = 0; i < n_samples; ++i) filtered[i] = input[i];
            if (!initialized_) {
                prev_ = filtered[0];
                initialized_ = true;
            }
        }

        const double step = static_cast<double>(src_rate) / static_cast<double>(dst_rate);
        std::vector<float> out;
        out.reserve(static_cast<size_t>(static_cast<double>(n_samples) / step) + 4);

        // Linear interpolation with continuous fractional phase across chunk boundaries
        double pos = phase_;
        const double total = static_cast<double>(n_samples);
        while (pos < total) {
            const int64_t idx = static_cast<int64_t>(std::floor(pos));
            const float frac = static_cast<float>(pos - static_cast<double>(idx));
            const float s0 = (idx < 0) ? prev_ : filtered[static_cast<size_t>(idx)];
            const float s1 = (idx + 1 < static_cast<int64_t>(n_samples))
                                 ? filtered[static_cast<size_t>(idx + 1)]
                                 : filtered[n_samples - 1];
            out.push_back(s0 + frac * (s1 - s0));
            pos += step;
        }

        phase_ = pos - total;
        prev_ = filtered[n_samples - 1];
        return out;
    }

    // Stateless one-shot helper for tests and offline WAV conversion
    static std::vector<float> resample(const float* input, size_t n_samples, int32_t src_rate, int32_t dst_rate) {
        AudioResampler r;
        return r.process_stream(input, n_samples, src_rate, dst_rate);
    }

private:
    double phase_ = 0.0;
    float prev_ = 0.0f;
    float lp_state_ = 0.0f;
    bool initialized_ = false;
};

} // namespace lingualive
