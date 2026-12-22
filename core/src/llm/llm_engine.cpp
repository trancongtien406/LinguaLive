#include "lingualive/llm_engine.hpp"

#include <algorithm>
#include <chrono>
#include <cstring>
#include <vector>

#ifdef LL_HAS_LLAMA
#include "llama.h"
#endif

namespace lingualive {

namespace {
std::once_flag g_llama_backend_once;
}

LlamaEngine::~LlamaEngine() {
    unload();
}

bool LlamaEngine::load_model(const std::string& gguf_path,
                             int32_t n_ctx,
                             bool use_gpu,
                             int32_t n_threads,
                             std::string* err) {
    std::lock_guard<std::mutex> lock(mu_);
#ifdef LL_HAS_LLAMA
    std::call_once(g_llama_backend_once, []() {
        llama_backend_init();
    });

    if (ctx_) {
        llama_free(ctx_);
        ctx_ = nullptr;
    }
    if (model_) {
        llama_model_free(model_);
        model_ = nullptr;
    }

    llama_model_params mparams = llama_model_default_params();
    mparams.n_gpu_layers = use_gpu ? 99 : 0;

    model_ = llama_model_load_from_file(gguf_path.c_str(), mparams);
    if (!model_) {
        if (err) *err = "Failed to load GGUF model: " + gguf_path;
        return false;
    }

    llama_context_params cparams = llama_context_default_params();
    cparams.n_ctx = static_cast<uint32_t>(std::clamp(n_ctx, 512, 2048));
    cparams.n_batch = 256;
    cparams.n_threads = std::max(1, n_threads);
    cparams.n_threads_batch = std::max(1, n_threads);

    ctx_ = llama_init_from_model(model_, cparams);
    if (!ctx_) {
        llama_model_free(model_);
        model_ = nullptr;
        if (err) *err = "Failed to create llama_context for: " + gguf_path;
        return false;
    }

    n_ctx_ = static_cast<int32_t>(cparams.n_ctx);
    model_path_ = gguf_path;
    return true;
#else
    if (err) *err = "llama.cpp runtime not compiled into core";
    return false;
#endif
}

void LlamaEngine::unload() {
    std::lock_guard<std::mutex> lock(mu_);
#ifdef LL_HAS_LLAMA
    if (ctx_) {
        llama_free(ctx_);
        ctx_ = nullptr;
    }
    if (model_) {
        llama_model_free(model_);
        model_ = nullptr;
    }
#endif
    model_path_.clear();
}

bool LlamaEngine::is_loaded() const noexcept {
    std::lock_guard<std::mutex> lock(mu_);
    return model_ != nullptr && ctx_ != nullptr;
}

std::string LlamaEngine::loaded_path() const {
    std::lock_guard<std::mutex> lock(mu_);
    return model_path_;
}

std::string LlamaEngine::strip_thinking_blocks(const std::string& raw) {
    std::string s = raw;
    while (true) {
        size_t start = s.find("<think>");
        if (start == std::string::npos) break;
        size_t end = s.find("</think>", start);
        if (end == std::string::npos) {
            s.erase(start);
            break;
        }
        s.erase(start, (end + 8) - start);
    }
    size_t first = s.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) return "";
    size_t last = s.find_last_not_of(" \t\r\n");
    return s.substr(first, last - first + 1);
}

bool LlamaEngine::generate_chat(const std::string& system_prompt,
                                const std::string& user_prompt,
                                const GenerationParams& params,
                                const std::atomic<bool>* cancel_flag,
                                std::function<void(const std::string& piece)> on_token,
                                GenerationResult& out_result,
                                std::string* err) {
    std::lock_guard<std::mutex> lock(mu_);
#ifdef LL_HAS_LLAMA
    if (!model_ || !ctx_) {
        if (err) *err = "LLM model is not loaded";
        return false;
    }

    const auto t_start = std::chrono::steady_clock::now();
    out_result = GenerationResult{};

    // Clear KV cache for clean, bounded-context generation
    llama_memory_clear(llama_get_memory(ctx_), true);
    llama_set_n_threads(ctx_, std::max(1, params.n_threads), std::max(1, params.n_threads));

    // Use model's native chat template via llama_chat_apply_template (supports Qwen3.5, HY-MT1.5 Hunyuan, etc.)
    std::string formatted;
    const char* tmpl = llama_model_chat_template(model_, nullptr);
    std::vector<llama_chat_message> msgs;
    if (!system_prompt.empty()) {
        msgs.push_back(llama_chat_message{"system", system_prompt.c_str()});
    }
    msgs.push_back(llama_chat_message{"user", user_prompt.c_str()});

    if (tmpl && tmpl[0] != '\0') {
        int32_t needed = llama_chat_apply_template(tmpl, msgs.data(), msgs.size(), true, nullptr, 0);
        if (needed > 0) {
            formatted.resize(static_cast<size_t>(needed));
            llama_chat_apply_template(tmpl, msgs.data(), msgs.size(), true, formatted.data(), needed);
        }
    }
    if (formatted.empty()) {
        formatted.reserve(system_prompt.size() + user_prompt.size() + 128);
        if (!system_prompt.empty()) {
            formatted += "<|im_start|>system\n" + system_prompt + "<|im_end|>\n";
        }
        formatted += "<|im_start|>user\n" + user_prompt + "<|im_end|>\n<|im_start|>assistant\n";
    }
    // Disable thinking mode only for Qwen models that use <think> tags
    if (params.disable_thinking && formatted.find("<|im_start|>") != std::string::npos) {
        formatted += "<think>\n\n</think>\n";
    }

    const llama_vocab* vocab = llama_model_get_vocab(model_);
    const int n_prompt_est = -llama_tokenize(vocab, formatted.c_str(), static_cast<int32_t>(formatted.size()),
                                             nullptr, 0, true, true);
    if (n_prompt_est <= 0) {
        if (err) *err = "Failed to tokenize prompt";
        return false;
    }

    std::vector<llama_token> prompt_tokens(static_cast<size_t>(n_prompt_est));
    const int n_prompt = llama_tokenize(vocab, formatted.c_str(), static_cast<int32_t>(formatted.size()),
                                        prompt_tokens.data(), static_cast<int32_t>(prompt_tokens.size()),
                                        true, true);
    if (n_prompt < 0) {
        if (err) *err = "Tokenization error";
        return false;
    }
    prompt_tokens.resize(static_cast<size_t>(n_prompt));

    if (n_prompt >= n_ctx_ - 16) {
        // Truncate oldest tokens if prompt exceeds bounded context window
        const size_t keep = static_cast<size_t>(n_ctx_ - 64);
        prompt_tokens.erase(prompt_tokens.begin(), prompt_tokens.end() - static_cast<std::ptrdiff_t>(keep));
    }
    out_result.prompt_tokens = static_cast<int32_t>(prompt_tokens.size());

    // Sampler chain
    auto sparams = llama_sampler_chain_default_params();
    llama_sampler* sampler = llama_sampler_chain_init(sparams);
    if (params.temperature <= 0.01f) {
        llama_sampler_chain_add(sampler, llama_sampler_init_greedy());
    } else {
        llama_sampler_chain_add(sampler, llama_sampler_init_top_p(params.top_p, 1));
        llama_sampler_chain_add(sampler, llama_sampler_init_temp(params.temperature));
        llama_sampler_chain_add(sampler, llama_sampler_init_dist(42));
    }

    // Evaluate prompt in chunks of n_batch using modern llama_batch_ext + llama_process API
    llama_batch_ext* batch = llama_batch_ext_init(ctx_);
    if (!batch) {
        llama_sampler_free(sampler);
        if (err) *err = "llama_batch_ext_init failed";
        return false;
    }

    const size_t batch_cap = 256;
    for (size_t offset = 0; offset < prompt_tokens.size(); offset += batch_cap) {
        if (cancel_flag && cancel_flag->load(std::memory_order_acquire)) {
            llama_batch_ext_free(batch);
            llama_sampler_free(sampler);
            out_result.cancelled = true;
            return true;
        }
        llama_batch_ext_clear(batch);
        const size_t chunk = std::min(batch_cap, prompt_tokens.size() - offset);
        int32_t last_idx = -1;
        for (size_t k = 0; k < chunk; ++k) {
            last_idx = llama_batch_ext_add_token(batch, 0, prompt_tokens[offset + k]);
            const llama_pos pos = static_cast<llama_pos>(offset + k);
            llama_batch_ext_set_pos(batch, last_idx, &pos);
        }
        const bool is_last_chunk = (offset + chunk >= prompt_tokens.size());
        if (is_last_chunk && last_idx >= 0) {
            llama_batch_ext_set_output_logits(batch, last_idx, true);
        }
        if (llama_process(ctx_, LLAMA_PROCESS_TYPE_DECODE, batch) != 0) {
            llama_batch_ext_free(batch);
            llama_sampler_free(sampler);
            if (err) *err = "llama_process failed during prompt prefill";
            return false;
        }
    }

    std::string generated;
    generated.reserve(static_cast<size_t>(params.max_tokens) * 4);
    bool got_first = false;

    for (int32_t i = 0; i < params.max_tokens; ++i) {
        if (cancel_flag && cancel_flag->load(std::memory_order_acquire)) {
            out_result.cancelled = true;
            break;
        }

        const llama_token tok = llama_sampler_sample(sampler, ctx_, -1);
        if (llama_vocab_is_eog(vocab, tok) || tok == llama_vocab_eos(vocab)) {
            break;
        }

        char piece_buf[256];
        const int n = llama_token_to_piece(vocab, tok, piece_buf, sizeof(piece_buf), 0, true);
        if (n > 0) {
            std::string piece(piece_buf, static_cast<size_t>(n));
            if (piece.find("<|im_end|>") != std::string::npos ||
                piece.find("<｜hy_place▁holder▁no▁2｜>") != std::string::npos) {
                break;
            }
            if (!got_first) {
                got_first = true;
                out_result.ttft_ms = std::chrono::duration<double, std::milli>(
                                         std::chrono::steady_clock::now() - t_start)
                                         .count();
            }
            generated += piece;
            ++out_result.generated_tokens;
            if (on_token) on_token(piece);
        }

        llama_batch_ext_clear(batch);
        const int32_t next_idx = llama_batch_ext_add_token(batch, 0, tok);
        if (next_idx < 0) break;
        const llama_pos next_pos = static_cast<llama_pos>(prompt_tokens.size() + static_cast<size_t>(i));
        llama_batch_ext_set_pos(batch, next_idx, &next_pos);
        llama_batch_ext_set_output_logits(batch, next_idx, true);
        if (llama_process(ctx_, LLAMA_PROCESS_TYPE_DECODE, batch) != 0) {
            break;
        }
    }

    llama_batch_ext_free(batch);
    llama_sampler_free(sampler);

    const auto t_end = std::chrono::steady_clock::now();
    out_result.total_ms = std::chrono::duration<double, std::milli>(t_end - t_start).count();
    if (out_result.total_ms > 0.0 && out_result.generated_tokens > 0) {
        out_result.tokens_per_sec = (static_cast<double>(out_result.generated_tokens) * 1000.0) / out_result.total_ms;
    }
    out_result.text = strip_thinking_blocks(generated);
    return true;
#else
    if (err) *err = "llama.cpp runtime not compiled";
    return false;
#endif
}

} // namespace lingualive
