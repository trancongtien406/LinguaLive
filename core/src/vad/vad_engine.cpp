#include "lingualive/vad_engine.hpp"

#include <cmath>
#include <algorithm>

#ifdef LL_HAS_WHISPER
#include "whisper.h"
#endif

namespace lingualive {

VadEngine::~VadEngine() {
    unload();
}

bool VadEngine::load_model(const std::string& ggml_silero_path, int32_t n_threads, std::string* err) {
    std::lock_guard<std::mutex> lock(mu_);
#ifdef LL_HAS_WHISPER
    if (vctx_) {
        whisper_vad_free(vctx_);
        vctx_ = nullptr;
    }
    whisper_vad_context_params params = whisper_vad_default_context_params();
    params.n_threads = std::max(1, n_threads);
    params.use_gpu = false; // Silero VAD is tiny (<1MB), CPU is faster & avoids GPU sync overhead
    vctx_ = whisper_vad_init_from_file_with_params(ggml_silero_path.c_str(), params);
    if (!vctx_) {
        if (err) *err = "Failed to load Silero VAD GGML model: " + ggml_silero_path;
        return false;
    }
    in_speech_ = false;
    speech_frames_ = 0;
    silence_frames_ = 0;
    return true;
#else
    if (err) *err = "whisper.cpp runtime not compiled into core";
    return false;
#endif
}

void VadEngine::unload() {
    std::lock_guard<std::mutex> lock(mu_);
#ifdef LL_HAS_WHISPER
    if (vctx_) {
        whisper_vad_free(vctx_);
        vctx_ = nullptr;
    }
#endif
    in_speech_ = false;
    speech_frames_ = 0;
    silence_frames_ = 0;
}

bool VadEngine::is_model_loaded() const noexcept {
    std::lock_guard<std::mutex> lock(mu_);
    return vctx_ != nullptr;
}

void VadEngine::set_threshold(float speech_threshold, int32_t min_silence_ms) {
    std::lock_guard<std::mutex> lock(mu_);
    threshold_ = std::clamp(speech_threshold, 0.1f, 0.95f);
    min_silence_frames_ = std::max(5, min_silence_ms / 32);
}

void VadEngine::reset_utterance() {
    std::lock_guard<std::mutex> lock(mu_);
#ifdef LL_HAS_WHISPER
    if (vctx_) {
        whisper_vad_reset_state(vctx_);
    }
#endif
    in_speech_ = false;
    speech_frames_ = 0;
    silence_frames_ = 0;
}

VadEngine::FrameResult VadEngine::process_frame_16k(const float* samples_512, size_t n_samples) {
    std::lock_guard<std::mutex> lock(mu_);
    FrameResult res{};
    if (!samples_512 || n_samples == 0) return res;

    float prob = 0.0f;
#ifdef LL_HAS_WHISPER
    if (vctx_ && n_samples >= 512) {
        if (whisper_vad_detect_speech_no_reset(vctx_, samples_512, static_cast<int>(n_samples))) {
            const int n = whisper_vad_n_probs(vctx_);
            const float* probs = whisper_vad_probs(vctx_);
            if (n > 0 && probs) {
                prob = probs[n - 1];
            }
        }
    } else
#endif
    {
        // Calibrated energy + zero-crossing rate fallback when Silero VAD file is not yet loaded
        double sum_sq = 0.0;
        int zcr = 0;
        for (size_t i = 0; i < n_samples; ++i) {
            sum_sq += static_cast<double>(samples_512[i]) * samples_512[i];
            if (i > 0 && ((samples_512[i] >= 0.0f) != (samples_512[i - 1] >= 0.0f))) {
                ++zcr;
            }
        }
        const float rms = std::sqrt(static_cast<float>(sum_sq / static_cast<double>(n_samples)));
        const float zcr_rate = static_cast<float>(zcr) / static_cast<float>(n_samples);
        const bool speech_band = (rms > 0.018f && zcr_rate > 0.02f && zcr_rate < 0.35f);
        prob = speech_band ? std::clamp(rms * 14.0f, 0.0f, 0.99f) : std::clamp(rms * 4.0f, 0.0f, 0.4f);
    }

    res.speech_prob = prob;
    const bool above = prob >= threshold_;

    if (!in_speech_) {
        if (above) {
            ++speech_frames_;
            if (speech_frames_ >= min_speech_frames_) {
                in_speech_ = true;
                silence_frames_ = 0;
                res.speech_started = true;
            }
        } else {
            speech_frames_ = 0;
        }
    } else {
        if (above) {
            silence_frames_ = 0;
        } else {
            ++silence_frames_;
            if (silence_frames_ >= min_silence_frames_) {
                in_speech_ = false;
                speech_frames_ = 0;
                silence_frames_ = 0;
                res.speech_ended = true;
            }
        }
    }

    res.is_speech = in_speech_;
    return res;
}

} // namespace lingualive
