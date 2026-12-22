#include "lingualive/smart_reply_engine.hpp"
#include "lingualive/event_bus.hpp"

#include <algorithm>
#include <cctype>
#include <sstream>
#include <vector>

namespace lingualive {

bool SmartReplyEngine::should_trigger_reply(const std::string& partner_text) {
    if (partner_text.size() < 4) return false;
    std::string lower = partner_text;
    std::transform(lower.begin(), lower.end(), lower.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    if (lower == "ok" || lower == "okay" || lower == "yeah" || lower == "uh-huh" || lower == "um" || lower == "hmm") {
        return false;
    }
    if (partner_text.find('?') != std::string::npos || partner_text.find("？") != std::string::npos) {
        return true;
    }
    int spaces = 0;
    for (char c : partner_text) {
        if (c == ' ') ++spaces;
    }
    return spaces >= 1 || partner_text.size() >= 9;
}

std::string SmartReplyEngine::hangul_to_vi_phonetic(const std::string& utf8_text) {
    // Mathematical decomposition of Unicode Hangul Syllables (U+AC00..U+D7A3) into Vietnamese phonetic reading
    static const char* kInitials[19] = {
        "k", "kk", "n", "t", "tt", "r", "m", "p", "pp", "s", "ss", "", "ch", "tch", "ch", "kh", "th", "ph", "h"
    };
    static const char* kMedials[21] = {
        "a", "e", "ya", "ye", "ơ", "ê", "yơ", "yê", "ô", "oa", "oe", "uê", "yô", "u", "uơ", "uê", "uy", "yu", "ư", "ưi", "i"
    };
    static const char* kFinals[28] = {
        "", "k", "k", "k", "n", "n", "n", "t", "l", "k", "m", "p", "l", "l", "p", "l", "m", "p", "p", "t", "t", "ng", "t", "t", "k", "t", "p", "t"
    };

    std::string out;
    bool prev_hangul = false;
    size_t i = 0;
    while (i < utf8_text.size()) {
        const unsigned char c = static_cast<unsigned char>(utf8_text[i]);
        uint32_t cp = 0;
        size_t step = 1;
        if (c < 0x80) {
            cp = c;
        } else if ((c & 0xE0) == 0xC0 && i + 1 < utf8_text.size()) {
            cp = ((c & 0x1F) << 6) | (static_cast<unsigned char>(utf8_text[i + 1]) & 0x3F);
            step = 2;
        } else if ((c & 0xF0) == 0xE0 && i + 2 < utf8_text.size()) {
            cp = ((c & 0x0F) << 12) |
                 ((static_cast<unsigned char>(utf8_text[i + 1]) & 0x3F) << 6) |
                 (static_cast<unsigned char>(utf8_text[i + 2]) & 0x3F);
            step = 3;
        } else if ((c & 0xF8) == 0xF0 && i + 3 < utf8_text.size()) {
            cp = ((c & 0x07) << 18) |
                 ((static_cast<unsigned char>(utf8_text[i + 1]) & 0x3F) << 12) |
                 ((static_cast<unsigned char>(utf8_text[i + 2]) & 0x3F) << 6) |
                 (static_cast<unsigned char>(utf8_text[i + 3]) & 0x3F);
            step = 4;
        }

        if (cp >= 0xAC00 && cp <= 0xD7A3) {
            if (prev_hangul) out.push_back('-');
            const uint32_t s_idx = cp - 0xAC00;
            const uint32_t ini = s_idx / 588;
            const uint32_t med = (s_idx % 588) / 28;
            const uint32_t fin = s_idx % 28;
            out += kInitials[ini];
            out += kMedials[med];
            out += kFinals[fin];
            prev_hangul = true;
        } else {
            out.append(utf8_text, i, step);
            prev_hangul = false;
        }
        i += step;
    }
    return out;
}

bool SmartReplyEngine::generate_suggestions(LlamaEngine& llm,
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
                                            std::string* err) {
    out_json.clear();
    out_ttft_ms = 0.0;
    if (!llm.is_loaded()) {
        if (err) *err = "Local LLM model is not loaded";
        return false;
    }

    // Retrieve grounded local knowledge (SQLite FTS5)
    std::string knowledge_block;
    if (store && store->is_open()) {
        auto docs = store->search_knowledge(partner_text_native.empty() ? partner_text : partner_text_native, 2);
        for (const auto& d : docs) {
            knowledge_block += "- " + d.title + ": " + d.content + "\n";
        }
    }

    // Ensure we have the partner's utterance in English so Qwen3.5 reasons with maximum logical accuracy
    std::string partner_en = partner_text;
    if (translator && translator->is_loaded() && partner_lang != "en") {
        double dummy_ms = 0.0;
        std::string en_tmp;
        if (translator->translate(partner_text, partner_lang, "en", store, &llm, n_threads, cancel_flag, en_tmp, dummy_ms) &&
            !en_tmp.empty()) {
            partner_en = std::move(en_tmp);
        }
    }

    // STAGE 1: Qwen3.5 reasons in concise English (highest logical coherence, low temperature = 0.2)
    std::ostringstream sys;
    sys << "You are a helpful conversation assistant. Context: "
        << (context_name.empty() ? "Everyday chat" : context_name) << ".\n"
        << "Write EXACTLY 3 short, logical, natural replies (max 10 words each, one per line, no numbering):\n"
        << "- Line 1: Affirmative / positive answer.\n"
        << "- Line 2: Negative / not yet / polite alternative answer.\n"
        << "- Line 3: Friendly follow-up or counter-question.\n"
        << "Example if someone asks \"Did you sleep well?\":\n"
        << "Yes, I slept great, thanks for asking!\n"
        << "Not really, I stayed up a bit late.\n"
        << "Pretty well! How about you?\n"
        << "Output ONLY the 3 lines in English. Never repeat the person's question verbatim.";

    std::ostringstream usr;
    if (!knowledge_block.empty()) {
        usr << "Facts:\n" << knowledge_block << "\n";
    }
    usr << "They said: \"" << partner_en << "\"\n3 logical replies:";

    LlamaEngine::GenerationParams gparams{};
    gparams.max_tokens = 96;
    gparams.n_threads = n_threads;
    gparams.temperature = 0.2f;
    gparams.top_p = 0.9f;
    gparams.disable_thinking = true;

    LlamaEngine::GenerationResult res{};
    if (!llm.generate_chat(sys.str(), usr.str(), gparams, cancel_flag, nullptr, res, err)) {
        return false;
    }
    out_ttft_ms = res.ttft_ms;
    if (res.cancelled) {
        out_json = "{\"utteranceId\":\"" + EventBus::escape_json(utterance_id) + "\",\"suggestions\":[],\"cancelled\":true}";
        return true;
    }

    auto clean_line = [](std::string s) -> std::string {
        size_t a = s.find_first_not_of(" \t\r\n-*•0123456789.)\"'");
        if (a == std::string::npos) return "";
        size_t b = s.find_last_not_of(" \t\r\n\"'");
        if (b < a) return "";
        return s.substr(a, b - a + 1);
    };

    std::vector<std::string> en_replies;
    std::istringstream iss(res.text);
    std::string line;
    while (std::getline(iss, line) && en_replies.size() < 3) {
        std::string c = clean_line(line);
        if (c.size() < 3 || c == partner_en) continue;
        if (std::find(en_replies.begin(), en_replies.end(), c) != en_replies.end()) continue;
        en_replies.push_back(std::move(c));
    }

    // STAGE 2: HY-MT1.5-1.8B translates each logical English reply into BOTH native_lang (Vietnamese) and partner_lang (Korean/etc.)
    const char* intents[3] = {"affirmative", "alternative", "followup"};
    const char* tones[3] = {"friendly", "polite", "friendly"};
    std::ostringstream json;
    json << "{\"utteranceId\":\"" << EventBus::escape_json(utterance_id) << "\",\"suggestions\":[";

    for (size_t i = 0; i < en_replies.size(); ++i) {
        if (cancel_flag && cancel_flag->load(std::memory_order_acquire)) break;

        std::string native_text = en_replies[i];
        if (translator && native_lang != "en") {
            double tms = 0.0;
            std::string tr_vi;
            if (translator->translate(en_replies[i], "en", native_lang, store, &llm,
                                      n_threads, cancel_flag, tr_vi, tms) && !tr_vi.empty()) {
                native_text = std::move(tr_vi);
            }
        }

        std::string target_text = en_replies[i];
        if (translator && partner_lang != "en") {
            double tms = 0.0;
            std::string tr_tgt;
            if (translator->translate(en_replies[i], "en", partner_lang, store, &llm,
                                      n_threads, cancel_flag, tr_tgt, tms) && !tr_tgt.empty()) {
                target_text = std::move(tr_tgt);
            }
        }

        std::string phon;
        if (partner_lang == "ko") {
            phon = hangul_to_vi_phonetic(target_text);
        }

        if (i > 0) json << ",";
        json << "{\"id\":\"r" << (i + 1) << "\","
             << "\"intent\":\"" << intents[i % 3] << "\","
             << "\"nativeText\":\"" << EventBus::escape_json(native_text) << "\","
             << "\"targetText\":\"" << EventBus::escape_json(target_text) << "\","
             << "\"pronunciationVi\":\"" << EventBus::escape_json(phon) << "\","
             << "\"sourceLanguage\":\"" << EventBus::escape_json(native_lang) << "\","
             << "\"targetLanguage\":\"" << EventBus::escape_json(partner_lang) << "\","
             << "\"tone\":\"" << tones[i % 3] << "\","
             << "\"requiresConfirmation\":false}";
    }
    json << "]}";
    out_json = json.str();
    return true;
}

} // namespace lingualive
