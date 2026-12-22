#pragma once

#include <atomic>
#include <cstdint>
#include <functional>
#include <mutex>
#include <string>

struct llama_model;
struct llama_context;

namespace lingualive {

/**
 * Local LLM & GGUF Translation Inference Engine powered by llama.cpp.
 * Used both for:
 *  - Qwen3.5-0.8B Q4_K_M (Conversation Intelligence & Smart Reply, thinking disabled)
 *  - HY-MT1.5-1.8B Q4_K_M (Dedicated Multilingual Translation)
 * Thread-safe per instance, supports cooperative cancellation, context 512..2048,
 * TTFT and tokens/sec telemetry, and strict prompt fencing.
 */
class LlamaEngine {
public:
    struct GenerationParams {
        int32_t max_tokens = 192;
        int32_t n_threads = 4;
        float temperature = 0.2f;
        float top_p = 0.9f;
        bool disable_thinking = true;
    };

    struct GenerationResult {
        std::string text;
        int32_t prompt_tokens = 0;
        int32_t generated_tokens = 0;
        double ttft_ms = 0.0;
        double total_ms = 0.0;
        double tokens_per_sec = 0.0;
        bool cancelled = false;
    };

    LlamaEngine() = default;
    ~LlamaEngine();

    LlamaEngine(const LlamaEngine&) = delete;
    LlamaEngine& operator=(const LlamaEngine&) = delete;

    bool load_model(const std::string& gguf_path,
                    int32_t n_ctx = 1024,
                    bool use_gpu = true,
                    int32_t n_threads = 4,
                    std::string* err = nullptr);
    void unload();
    bool is_loaded() const noexcept;
    std::string loaded_path() const;

    bool generate_chat(const std::string& system_prompt,
                       const std::string& user_prompt,
                       const GenerationParams& params,
                       const std::atomic<bool>* cancel_flag,
                       std::function<void(const std::string& piece)> on_token,
                       GenerationResult& out_result,
                       std::string* err = nullptr);

private:
    static std::string strip_thinking_blocks(const std::string& raw);

    mutable std::mutex mu_;
    llama_model* model_ = nullptr;
    llama_context* ctx_ = nullptr;
    std::string model_path_;
    int32_t n_ctx_ = 1024;
};

} // namespace lingualive
