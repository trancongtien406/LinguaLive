#include "lingualive/stt_engine.hpp"

#include <algorithm>
#include <chrono>
#include <cstring>
#include <sstream>

#ifdef LL_HAS_WHISPER
#include "whisper.h"
#endif

namespace lingualive {

SttEngine::~SttEngine() {
    unload();
}

bool SttEngine::load_model(const std::string& model_path, bool use_gpu, std::string* err) {
    std::lock_guard<std::mutex> lock(mu_);
#ifdef LL_HAS_WHISPER
    if (ctx_) {
        whisper_free(ctx_);
        ctx_ = nullptr;
    }
    whisper_context_params cparams = whisper_context_default_params();
    cparams.use_gpu = use_gpu;
    cparams.flash_attn = use_gpu;
    ctx_ = whisper_init_from_file_with_params(model_path.c_str(), cparams);
    if (!ctx_) {
        if (err) *err = "Failed to initialize whisper.cpp model: " + model_path;
        return false;
    }
    prev_partial_.clear();
    last_final_text_.clear();
    return true;
#else
    if (err) *err = "whisper.cpp runtime not enabled in build";
    return false;
#endif
}

void SttEngine::unload() {
    std::lock_guard<std::mutex> lock(mu_);
#ifdef LL_HAS_WHISPER
    if (ctx_) {
        whisper_free(ctx_);
        ctx_ = nullptr;
    }
#endif
    prev_partial_.clear();
}

bool SttEngine::is_loaded() const noexcept {
    std::lock_guard<std::mutex> lock(mu_);
    return ctx_ != nullptr;
}

void SttEngine::reset_stream_state() {
    std::lock_guard<std::mutex> lock(mu_);
    prev_partial_.clear();
}

std::string SttEngine::trim_and_clean(const std::string& raw) {
    std::string s = raw;
    // Strip common Whisper bracketed artifacts & multilingual YouTube/music hallucinations
    auto erase_all = [&](const std::string& pat) {
        size_t pos = 0;
        while ((pos = s.find(pat, pos)) != std::string::npos) {
            s.erase(pos, pat.size());
        }
    };
    erase_all("[BLANK_AUDIO]");
    erase_all("(silence)");
    erase_all("[Silence]");
    erase_all("[Music]");
    erase_all("(music)");
    erase_all("♪");

    size_t start = s.find_first_not_of(" \t\r\n");
    if (start == std::string::npos) return "";
    size_t end = s.find_last_not_of(" \t\r\n");
    s = s.substr(start, end - start + 1);

    // Filter known standalone Whisper noise hallucinations (EN / KO / ZH / JA / VI)
    static const char* kHallucinations[] = {
        "Thank you.", "Thank you", "Thanks for watching.", "Thanks for watching!",
        "Subtitles by", "MBC 뉴스", "구독과 좋아요", "시청해주셔서 감사합니다",
        "请不吝点赞", "感谢观看", "字幕由", "优优独播剧场",
        "ご視聴ありがとうございました", "チャンネル登録"
    };
    for (const char* h : kHallucinations) {
        if (s == h || s.find(h) == 0 && s.size() <= std::strlen(h) + 3) {
            return "";
        }
    }
    return s;
}

std::string SttEngine::longest_common_word_prefix(const std::string& a, const std::string& b) {
    std::istringstream sa(a), sb(b);
    std::string wa, wb, prefix;
    while ((sa >> wa) && (sb >> wb)) {
        if (wa != wb) break;
        if (!prefix.empty()) prefix.push_back(' ');
        prefix += wa;
    }
    return prefix;
}

bool SttEngine::transcribe(const float* pcm_16k,
                           size_t n_samples,
                           const std::string& language_hint,
                           const std::string& initial_prompt,
                           int32_t n_threads,
                           bool is_final,
                           const std::atomic<bool>* cancel_flag,
                           TranscriptResult& out_result,
                           std::string* err) {
    std::lock_guard<std::mutex> lock(mu_);
#ifdef LL_HAS_WHISPER
    if (!ctx_) {
        if (err) *err = "STT model is not loaded";
        return false;
    }
    if (!pcm_16k || n_samples < 1600) { // < 100ms
        out_result = TranscriptResult{};
        return true;
    }

    const auto t_start = std::chrono::steady_clock::now();

    whisper_full_params wparams = whisper_full_default_params(WHISPER_SAMPLING_GREEDY);
    wparams.n_threads = std::max(1, n_threads);
    wparams.print_realtime = false;
    wparams.print_progress = false;
    wparams.print_timestamps = false;
    wparams.print_special = false;
    wparams.translate = false;
    wparams.single_segment = !is_final;
    // Disable rolling context prompt to prevent cross-utterance hallucination loops ("Thank you.")
    wparams.no_context = true;
    wparams.initial_prompt = nullptr;
    wparams.suppress_blank = true;
    wparams.suppress_nst = true;
    wparams.no_speech_thold = 0.65f;
    wparams.entropy_thold = 2.4f;
    wparams.logprob_thold = -0.8f;
    wparams.temperature = 0.0f;
    wparams.max_tokens = is_final ? 64 : 28;

    const bool auto_lang = language_hint.empty() || language_hint == "auto";
    wparams.detect_language = false;
    wparams.language = auto_lang ? "auto" : language_hint.c_str();

    if (cancel_flag) {
        wparams.abort_callback = [](void* user_data) -> bool {
            auto* flag = static_cast<const std::atomic<bool>*>(user_data);
            return flag && flag->load(std::memory_order_acquire);
        };
        wparams.abort_callback_user_data = const_cast<std::atomic<bool>*>(cancel_flag);
    }

    const int rc = whisper_full(ctx_, wparams, pcm_16k, static_cast<int>(n_samples));
    const auto t_end = std::chrono::steady_clock::now();
    out_result.latency_ms = std::chrono::duration<double, std::milli>(t_end - t_start).count();

    if (rc != 0) {
        if (err) *err = "whisper_full failed with code " + std::to_string(rc);
        return false;
    }

    std::string combined;
    int64_t first_t0 = 0;
    int64_t last_t1 = 0;
    const int n_seg = whisper_full_n_segments(ctx_);
    for (int i = 0; i < n_seg; ++i) {
        const char* seg_text = whisper_full_get_segment_text(ctx_, i);
        if (seg_text) {
            combined += seg_text;
        }
        if (i == 0) first_t0 = whisper_full_get_segment_t0(ctx_, i) * 10;
        last_t1 = whisper_full_get_segment_t1(ctx_, i) * 10;
    }

    out_result.text = trim_and_clean(combined);
    out_result.t0_ms = first_t0;
    out_result.t1_ms = last_t1;
    out_result.is_final = is_final;

    const int lang_id = whisper_full_lang_id(ctx_);
    if (lang_id >= 0) {
        const char* lang_str = whisper_lang_str(lang_id);
        if (lang_str) out_result.detected_language = lang_str;
    } else if (!auto_lang) {
        out_result.detected_language = language_hint;
    }

    if (is_final) {
        out_result.stable_prefix = out_result.text;
        prev_partial_.clear();
        if (!out_result.text.empty() && out_result.text == last_final_text_) {
            // Duplicate prevention across rapid re-triggers
            out_result.text.clear();
            out_result.stable_prefix.clear();
        } else if (!out_result.text.empty()) {
            last_final_text_ = out_result.text;
        }
    } else {
        out_result.stable_prefix = longest_common_word_prefix(prev_partial_, out_result.text);
        prev_partial_ = out_result.text;
    }

    return true;
#else
    if (err) *err = "whisper.cpp runtime not compiled";
    return false;
#endif
}

} // namespace lingualive
