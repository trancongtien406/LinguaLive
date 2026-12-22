#pragma once

#include "lingualive/llm_engine.hpp"
#include "lingualive/sqlite_store.hpp"

#include <atomic>
#include <string>

namespace lingualive {

/**
 * Bidirectional On-Device Translation Engine (Section 8).
 * Powered by a dedicated GGUF translation model (HY-MT1.5-1.8B Q4_K_M) via llama.cpp,
 * with optional low-RAM fallback to the loaded local LLM when device RAM <= 4 GB.
 * Preserves names, numbers, currencies, dates, negation, conditions, and personal glossary.
 */
class TranslationEngine {
public:
    bool load_model(const std::string& model_path, bool use_gpu, int32_t n_threads, std::string* err = nullptr);
    void unload();
    bool is_loaded() const noexcept { return dedicated_model_.is_loaded(); }

    bool translate(const std::string& text,
                   const std::string& source_lang,
                   const std::string& target_lang,
                   SqliteStore* store,
                   LlamaEngine* low_ram_fallback,
                   int32_t n_threads,
                   const std::atomic<bool>* cancel_flag,
                   std::string& out_translation,
                   double& out_latency_ms,
                   std::string* err = nullptr);

    static std::string language_display_name(const std::string& code);

private:
    LlamaEngine dedicated_model_;
};

} // namespace lingualive
