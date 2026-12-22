#pragma once

#include <atomic>
#include <cstdint>
#include <mutex>
#include <string>
#include <vector>

struct whisper_context;

namespace lingualive {

/**
 * Multilingual Speech-to-Text Engine powered by whisper.cpp.
 * Supports continuous recognition, automatic language detection, language hints,
 * sliding-window incremental decoding, stable-prefix extraction, and duplicate suppression.
 */
class SttEngine {
public:
    struct TranscriptResult {
        std::string text;
        std::string stable_prefix;
        std::string detected_language;
        float language_prob = 0.0f;
        int64_t t0_ms = 0;
        int64_t t1_ms = 0;
        double latency_ms = 0.0;
        bool is_final = false;
    };

    SttEngine() = default;
    ~SttEngine();

    SttEngine(const SttEngine&) = delete;
    SttEngine& operator=(const SttEngine&) = delete;

    bool load_model(const std::string& model_path, bool use_gpu = true, std::string* err = nullptr);
    void unload();
    bool is_loaded() const noexcept;

    /**
     * Transcribe 16 kHz mono float32 audio.
     * language_hint: "" or "auto" for automatic detection, or ISO code ("vi", "en", "ko", "ja", "zh").
     * initial_prompt: short rolling context from the previous utterance to improve continuity.
     */
    bool transcribe(const float* pcm_16k,
                    size_t n_samples,
                    const std::string& language_hint,
                    const std::string& initial_prompt,
                    int32_t n_threads,
                    bool is_final,
                    const std::atomic<bool>* cancel_flag,
                    TranscriptResult& out_result,
                    std::string* err = nullptr);

    void reset_stream_state();

private:
    static std::string longest_common_word_prefix(const std::string& a, const std::string& b);
    static std::string trim_and_clean(const std::string& raw);

    mutable std::mutex mu_;
    whisper_context* ctx_ = nullptr;
    std::string prev_partial_;
    std::string last_final_text_;
};

} // namespace lingualive
