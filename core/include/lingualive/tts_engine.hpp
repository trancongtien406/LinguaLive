#pragma once

#include <atomic>
#include <cstdint>
#include <functional>
#include <mutex>
#include <string>
#include <vector>

struct ov_context;

namespace lingualive {

/**
 * Multilingual TTS & Zero-shot Cross-lingual Voice Cloning Engine powered by omnivoice.cpp.
 * Supports 600+ languages (including vi, en, ko, ja, zh), reusable RVQ voice profiles,
 * streaming PCM chunks (24 kHz mono float32), and cooperative cancellation.
 */
class TtsEngine {
public:
    struct VoiceRefData {
        std::vector<int32_t> rvq_codes;
        int32_t ref_T = 0;
        int32_t num_codebooks = 0;
        std::string ref_transcript;
    };

    struct SynthResult {
        std::vector<float> pcm_24k;
        int32_t sample_rate = 24000;
        double first_audio_ms = 0.0;
        double total_ms = 0.0;
        bool cancelled = false;
    };

    TtsEngine() = default;
    ~TtsEngine();

    TtsEngine(const TtsEngine&) = delete;
    TtsEngine& operator=(const TtsEngine&) = delete;

    bool load_models(const std::string& base_gguf_path,
                     const std::string& codec_gguf_path,
                     bool use_gpu = true,
                     std::string* err = nullptr);
    void unload();
    bool is_loaded() const noexcept;

    /**
     * Extract reusable RVQ voice tokens from 24 kHz mono float32 reference audio.
     * Performs SNR / clipping validation before encoding.
     */
    bool extract_voice_profile(const float* ref_pcm_24k,
                               size_t n_samples,
                               const std::string& ref_transcript,
                               VoiceRefData& out_ref,
                               std::string* err = nullptr);

    /**
     * Synthesize speech using either default voice (voice_ref == nullptr) or personal voice clone.
     * If on_chunk is non-empty, streams PCM chunks as they decode.
     */
    bool synthesize(const std::string& text,
                    const std::string& lang,
                    const VoiceRefData* voice_ref,
                    float speed,
                    const std::atomic<bool>* cancel_flag,
                    std::function<bool(const float* samples, size_t n_samples, int32_t sr)> on_chunk,
                    SynthResult& out_result,
                    std::string* err = nullptr);

    // Save/load cached RVQ voice profile to/from local binary file
    static bool save_voice_ref(const std::string& path, const VoiceRefData& ref);
    static bool load_voice_ref(const std::string& path, VoiceRefData& out_ref);

    // Check microphone recording quality for My Voice onboarding (RMS, clipping, duration)
    static bool validate_reference_audio(const float* pcm_24k, size_t n_samples, std::string* err);

private:
    mutable std::mutex mu_;
    ov_context* ov_ = nullptr;
    std::string base_path_;
    std::string codec_path_;
};

} // namespace lingualive
