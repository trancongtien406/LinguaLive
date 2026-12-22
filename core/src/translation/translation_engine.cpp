#include "lingualive/translation_engine.hpp"

#include <sstream>

namespace lingualive {

bool TranslationEngine::load_model(const std::string& model_path, bool use_gpu, int32_t n_threads, std::string* err) {
    // 512-token context is plenty for realtime conversational sentences & keeps KV cache tiny
    return dedicated_model_.load_model(model_path, 512, use_gpu, n_threads, err);
}

void TranslationEngine::unload() {
    dedicated_model_.unload();
}

std::string TranslationEngine::language_display_name(const std::string& code) {
    if (code == "vi") return "Vietnamese";
    if (code == "en") return "English";
    if (code == "ko") return "Korean";
    if (code == "ja") return "Japanese";
    if (code == "zh") return "Chinese";
    if (code == "fr") return "French";
    if (code == "de") return "German";
    if (code == "es") return "Spanish";
    return code.empty() ? "English" : code;
}

bool TranslationEngine::translate(const std::string& text,
                                  const std::string& source_lang,
                                  const std::string& target_lang,
                                  SqliteStore* store,
                                  LlamaEngine* low_ram_fallback,
                                  int32_t n_threads,
                                  const std::atomic<bool>* cancel_flag,
                                  std::string& out_translation,
                                  double& out_latency_ms,
                                  std::string* err) {
    out_translation.clear();
    out_latency_ms = 0.0;
    if (text.empty()) return true;
    if (source_lang == target_lang && !source_lang.empty()) {
        out_translation = text;
        return true;
    }

    LlamaEngine* engine = dedicated_model_.is_loaded() ? &dedicated_model_ : low_ram_fallback;
    if (!engine || !engine->is_loaded()) {
        if (err) *err = "No translation model is loaded";
        return false;
    }

    std::string glossary_hint;
    if (store && store->is_open()) {
        auto docs = store->search_knowledge(text, 2);
        for (const auto& d : docs) {
            if (d.category == "glossary") {
                glossary_hint += "- " + d.title + ": " + d.content + "\n";
            }
        }
    }

    const std::string src_name = language_display_name(source_lang);
    const std::string tgt_name = language_display_name(target_lang);

    std::string sys_str;
    std::ostringstream usr;
    if (dedicated_model_.is_loaded()) {
        // Native Tencent HY-MT1.5 prompt format (produces clean, idiomatic VI/KO/ZH/JA/EN translations)
        if (!glossary_hint.empty()) {
            usr << "Glossary:\n" << glossary_hint << "\n";
        }
        usr << "Translate the following segment into " << tgt_name
            << ", without additional explanation.\n\n" << text;
    } else {
        sys_str = "Translate " + src_name + " to " + tgt_name +
                  ". Output ONLY the translation. Preserve names, numbers, dates, currencies, and negation.";
        if (!glossary_hint.empty()) {
            usr << "Glossary:\n" << glossary_hint << "\n";
        }
        usr << text;
    }

    LlamaEngine::GenerationParams gparams{};
    gparams.max_tokens = 96;
    gparams.n_threads = n_threads;
    gparams.temperature = 0.0f; // Deterministic, faithful translation
    gparams.disable_thinking = true;

    LlamaEngine::GenerationResult res{};
    if (!engine->generate_chat(sys_str, usr.str(), gparams, cancel_flag, nullptr, res, err)) {
        return false;
    }
    out_translation = res.text;
    out_latency_ms = res.total_ms;
    return true;
}

} // namespace lingualive
