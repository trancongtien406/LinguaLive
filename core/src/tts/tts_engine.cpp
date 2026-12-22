#include "lingualive/tts_engine.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <fstream>

#ifdef LL_HAS_OMNIVOICE
#include "omnivoice.h"
#endif

namespace lingualive {

TtsEngine::~TtsEngine() {
    unload();
}

bool TtsEngine::load_models(const std::string& base_gguf_path,
                            const std::string& codec_gguf_path,
                            bool use_gpu,
                            std::string* err) {
    std::lock_guard<std::mutex> lock(mu_);
#ifdef LL_HAS_OMNIVOICE
    if (ov_) {
        ov_free(ov_);
        ov_ = nullptr;
    }
    ov_init_params params{};
    ov_init_default_params(&params);
    params.model_path = base_gguf_path.c_str();
    params.codec_path = codec_gguf_path.c_str();
    params.use_fa = use_gpu;
    params.device = use_gpu ? nullptr : "CPU";

    ov_ = ov_init(&params);
    if (!ov_) {
        const char* ov_err = ov_last_error();
        if (err) {
            *err = std::string("omnivoice.cpp ov_init failed: ") + (ov_err ? ov_err : "unknown error");
        }
        return false;
    }
    base_path_ = base_gguf_path;
    codec_path_ = codec_gguf_path;
    return true;
#else
    if (err) *err = "omnivoice.cpp runtime not compiled into core";
    return false;
#endif
}

void TtsEngine::unload() {
    std::lock_guard<std::mutex> lock(mu_);
#ifdef LL_HAS_OMNIVOICE
    if (ov_) {
        ov_free(ov_);
        ov_ = nullptr;
    }
#endif
    base_path_.clear();
    codec_path_.clear();
}

bool TtsEngine::is_loaded() const noexcept {
    std::lock_guard<std::mutex> lock(mu_);
    return ov_ != nullptr;
}

bool TtsEngine::validate_reference_audio(const float* pcm_24k, size_t n_samples, std::string* err) {
    if (!pcm_24k || n_samples < 24000 * 2) {
        if (err) *err = "Reference audio must be at least 2 seconds at 24 kHz";
        return false;
    }
    if (n_samples > 24000 * 30) {
        if (err) *err = "Reference audio exceeds maximum 30 seconds";
        return false;
    }
    double sum_sq = 0.0;
    size_t clipped = 0;
    for (size_t i = 0; i < n_samples; ++i) {
        const float s = pcm_24k[i];
        sum_sq += static_cast<double>(s) * s;
        if (std::fabs(s) >= 0.995f) ++clipped;
    }
    const float rms = std::sqrt(static_cast<float>(sum_sq / static_cast<double>(n_samples)));
    if (rms < 0.005f) {
        if (err) *err = "Reference audio is too quiet or silent (RMS < 0.005)";
        return false;
    }
    if (static_cast<double>(clipped) / static_cast<double>(n_samples) > 0.05) {
        if (err) *err = "Reference audio has excessive clipping (>5% samples)";
        return false;
    }
    return true;
}

bool TtsEngine::extract_voice_profile(const float* ref_pcm_24k,
                                      size_t n_samples,
                                      const std::string& ref_transcript,
                                      VoiceRefData& out_ref,
                                      std::string* err) {
    if (!validate_reference_audio(ref_pcm_24k, n_samples, err)) {
        return false;
    }
    std::lock_guard<std::mutex> lock(mu_);
#ifdef LL_HAS_OMNIVOICE
    if (!ov_) {
        if (err) *err = "OmniVoice TTS models are not loaded";
        return false;
    }
    ov_voice_ref ref{};
    const ov_status rc = ov_extract_voice_ref(ov_, ref_pcm_24k, static_cast<int>(n_samples), &ref);
    if (rc != OV_STATUS_OK) {
        const char* ov_err = ov_last_error();
        if (err) *err = std::string("ov_extract_voice_ref failed: ") + (ov_err ? ov_err : "unknown");
        return false;
    }

    const size_t total = static_cast<size_t>(ref.num_codebooks) * static_cast<size_t>(ref.ref_T);
    out_ref.rvq_codes.assign(ref.ref_codes, ref.ref_codes + total);
    out_ref.ref_T = ref.ref_T;
    out_ref.num_codebooks = ref.num_codebooks;
    out_ref.ref_transcript = ref_transcript;

    ov_voice_ref_free(&ref);
    return true;
#else
    if (err) *err = "omnivoice.cpp runtime not compiled";
    return false;
#endif
}

bool TtsEngine::synthesize(const std::string& text,
                           const std::string& lang,
                           const VoiceRefData* voice_ref,
                           float /*speed*/,
                           const std::atomic<bool>* cancel_flag,
                           std::function<bool(const float*, size_t, int32_t)> on_chunk,
                           SynthResult& out_result,
                           std::string* err) {
    std::lock_guard<std::mutex> lock(mu_);
#ifdef LL_HAS_OMNIVOICE
    if (!ov_) {
        if (err) *err = "OmniVoice TTS models are not loaded";
        return false;
    }
    if (text.empty()) {
        if (err) *err = "Empty text passed to TTS";
        return false;
    }

    const auto t_start = std::chrono::steady_clock::now();
    out_result = SynthResult{};

    ov_tts_params params{};
    ov_tts_default_params(&params);
    params.text = text.c_str();
    params.lang = lang.empty() ? "" : lang.c_str();
    // Use balanced MaskGIT steps (16) for lower mobile latency while retaining naturalness
    params.mg_num_step = 16;

    if (voice_ref && !voice_ref->rvq_codes.empty() && voice_ref->ref_T > 0) {
        params.ref_audio_tokens = voice_ref->rvq_codes.data();
        params.ref_T = voice_ref->ref_T;
        params.ref_text = voice_ref->ref_transcript.empty() ? nullptr : voice_ref->ref_transcript.c_str();
    } else {
        params.instruct = "female, young adult, moderate pitch";
    }

    struct CallbackBridge {
        const std::atomic<bool>* cancel_flag;
        std::function<bool(const float*, size_t, int32_t)>* on_chunk;
        std::chrono::steady_clock::time_point t_start;
        double* first_audio_ms;
        bool got_first = false;
    } bridge{cancel_flag, &on_chunk, t_start, &out_result.first_audio_ms, false};

    if (cancel_flag) {
        params.cancel = [](void* ud) -> bool {
            auto* b = static_cast<CallbackBridge*>(ud);
            return b->cancel_flag && b->cancel_flag->load(std::memory_order_acquire);
        };
        params.cancel_user_data = &bridge;
    }

    if (on_chunk) {
        params.on_chunk = [](const float* samples, int n_samples, void* ud) -> bool {
            auto* b = static_cast<CallbackBridge*>(ud);
            if (b->cancel_flag && b->cancel_flag->load(std::memory_order_acquire)) {
                return false;
            }
            if (!b->got_first) {
                b->got_first = true;
                *(b->first_audio_ms) = std::chrono::duration<double, std::milli>(
                                           std::chrono::steady_clock::now() - b->t_start)
                                           .count();
            }
            return (*(b->on_chunk))(samples, static_cast<size_t>(n_samples), 24000);
        };
        params.on_chunk_user_data = &bridge;
    }

    ov_audio audio{};
    const ov_status rc = ov_synthesize(ov_, &params, &audio);
    const auto t_end = std::chrono::steady_clock::now();
    out_result.total_ms = std::chrono::duration<double, std::milli>(t_end - t_start).count();

    if (rc == OV_STATUS_CANCELLED) {
        ov_audio_free(&audio);
        out_result.cancelled = true;
        return true;
    }
    if (rc != OV_STATUS_OK) {
        ov_audio_free(&audio);
        const char* ov_err = ov_last_error();
        if (err) *err = std::string("ov_synthesize failed: ") + (ov_err ? ov_err : "unknown");
        return false;
    }

    if (!on_chunk && audio.samples && audio.n_samples > 0) {
        out_result.pcm_24k.assign(audio.samples, audio.samples + audio.n_samples);
        out_result.sample_rate = audio.sample_rate;
        out_result.first_audio_ms = out_result.total_ms;
    }
    ov_audio_free(&audio);
    return true;
#else
    if (err) *err = "omnivoice.cpp runtime not compiled";
    return false;
#endif
}

bool TtsEngine::save_voice_ref(const std::string& path, const VoiceRefData& ref) {
    std::ofstream out(path, std::ios::binary);
    if (!out.is_open()) return false;
    const uint32_t magic = 0x4C4C5652; // "LLVR"
    const uint32_t version = 1;
    const uint32_t n_codes = static_cast<uint32_t>(ref.rvq_codes.size());
    const uint32_t tx_len = static_cast<uint32_t>(ref.ref_transcript.size());

    out.write(reinterpret_cast<const char*>(&magic), sizeof(magic));
    out.write(reinterpret_cast<const char*>(&version), sizeof(version));
    out.write(reinterpret_cast<const char*>(&ref.ref_T), sizeof(ref.ref_T));
    out.write(reinterpret_cast<const char*>(&ref.num_codebooks), sizeof(ref.num_codebooks));
    out.write(reinterpret_cast<const char*>(&n_codes), sizeof(n_codes));
    if (n_codes > 0) {
        out.write(reinterpret_cast<const char*>(ref.rvq_codes.data()), static_cast<std::streamsize>(n_codes * sizeof(int32_t)));
    }
    out.write(reinterpret_cast<const char*>(&tx_len), sizeof(tx_len));
    if (tx_len > 0) {
        out.write(ref.ref_transcript.data(), static_cast<std::streamsize>(tx_len));
    }
    return out.good();
}

bool TtsEngine::load_voice_ref(const std::string& path, VoiceRefData& out_ref) {
    std::ifstream in(path, std::ios::binary);
    if (!in.is_open()) return false;
    uint32_t magic = 0, version = 0, n_codes = 0, tx_len = 0;
    in.read(reinterpret_cast<char*>(&magic), sizeof(magic));
    in.read(reinterpret_cast<char*>(&version), sizeof(version));
    if (magic != 0x4C4C5652 || version != 1) return false;
    in.read(reinterpret_cast<char*>(&out_ref.ref_T), sizeof(out_ref.ref_T));
    in.read(reinterpret_cast<char*>(&out_ref.num_codebooks), sizeof(out_ref.num_codebooks));
    in.read(reinterpret_cast<char*>(&n_codes), sizeof(n_codes));
    if (n_codes > 500000) return false; // sanity bound
    out_ref.rvq_codes.resize(n_codes);
    if (n_codes > 0) {
        in.read(reinterpret_cast<char*>(out_ref.rvq_codes.data()), static_cast<std::streamsize>(n_codes * sizeof(int32_t)));
    }
    in.read(reinterpret_cast<char*>(&tx_len), sizeof(tx_len));
    if (tx_len > 65536) return false;
    out_ref.ref_transcript.resize(tx_len);
    if (tx_len > 0) {
        in.read(out_ref.ref_transcript.data(), static_cast<std::streamsize>(tx_len));
    }
    return in.good();
}

} // namespace lingualive
