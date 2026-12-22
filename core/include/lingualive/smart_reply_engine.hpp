#pragma once

#include "lingualive/llm_engine.hpp"
#include "lingualive/sqlite_store.hpp"
#include "lingualive/translation_engine.hpp"

#include <atomic>
#include <string>

namespace lingualive {

/**
 * Conversation Event Detector & 2-Stage Smart Reply Engine (Sections 9 & 10).
 * Stage 1: Qwen3.5-0.8B generates 3 natural, idiomatic Vietnamese replies given the translated utterance & context.
 * Stage 2: HY-MT1.5-1.8B translates each Vietnamese reply accurately into the partner's detected language.
 * Stage 3: Deterministic Hangul -> Vietnamese phonetic reading for Korean replies (0 ms, zero hallucination).
 */
class SmartReplyEngine {
public:
    static bool should_trigger_reply(const std::string& partner_text);

    static std::string hangul_to_vi_phonetic(const std::string& utf8_text);

    static bool generate_suggestions(LlamaEngine& llm,
                                     TranslationEngine* translator,
                                     SqliteStore* store,
                                     const std::string& utterance_id,
                                     const std::string& partner_text,
                                     const std::string& partner_text_native,
                                     const std::string& native_lang,
                                     const std::string& partner_lang,
                                     const std::string& context_name,
                                     const std::string& context_hint,
                                     int32_t n_threads,
                                     const std::atomic<bool>* cancel_flag,
                                     std::string& out_json,
                                     double& out_ttft_ms,
                                     std::string* err = nullptr);
};

} // namespace lingualive
