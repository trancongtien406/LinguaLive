#include "lingualive/engine.hpp"

#include <algorithm>
#include <chrono>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace fs = std::filesystem;

namespace lingualive {

namespace {
void ll_debug_log(const char* fmt, ...) {
    char buf[1024];
    va_list args;
    va_start(args, fmt);
    std::vsnprintf(buf, sizeof(buf), fmt, args);
    va_end(args);
    std::fprintf(stderr, "%s\n", buf);
    std::fflush(stderr);
    std::ofstream f("/tmp/lingualive_debug.log", std::ios::app);
    if (f.is_open()) {
        f << buf << "\n";
    }
}

void ll_dump_debug_wav_16k(const std::vector<float>& pcm) {
    if (pcm.empty()) return;
    std::ofstream f("/tmp/lingualive_last_capture_16k.wav", std::ios::binary);
    if (!f.is_open()) return;
    const uint32_t sr = 16000;
    const uint32_t data_bytes = static_cast<uint32_t>(pcm.size() * 2);
    const uint32_t riff_size = 36 + data_bytes;
    const uint16_t audio_fmt = 1, channels = 1, bits = 16, block_align = 2;
    const uint32_t fmt_sz = 16, byte_rate = sr * 2;
    f.write("RIFF", 4);
    f.write(reinterpret_cast<const char*>(&riff_size), 4);
    f.write("WAVEfmt ", 8);
    f.write(reinterpret_cast<const char*>(&fmt_sz), 4);
    f.write(reinterpret_cast<const char*>(&audio_fmt), 2);
    f.write(reinterpret_cast<const char*>(&channels), 2);
    f.write(reinterpret_cast<const char*>(&sr), 4);
    f.write(reinterpret_cast<const char*>(&byte_rate), 4);
    f.write(reinterpret_cast<const char*>(&block_align), 2);
    f.write(reinterpret_cast<const char*>(&bits), 2);
    f.write("data", 4);
    f.write(reinterpret_cast<const char*>(&data_bytes), 4);
    for (float s : pcm) {
        if (s > 1.0f) s = 1.0f;
        if (s < -1.0f) s = -1.0f;
        int16_t v = static_cast<int16_t>(s * 32767.0f);
        f.write(reinterpret_cast<const char*>(&v), 2);
    }
}

std::string make_id(const char* prefix, uint64_t counter) {
    const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                        std::chrono::system_clock::now().time_since_epoch())
                        .count();
    char buf[64];
    std::snprintf(buf, sizeof(buf), "%s-%lld-%llu", prefix, static_cast<long long>(ms),
                  static_cast<unsigned long long>(counter));
    return std::string(buf);
}
} // namespace

Engine::Engine(const ll_engine_config_t& cfg)
    : cfg_(cfg),
      data_dir_(cfg.data_dir ? cfg.data_dir : "./lingualive_data"),
      models_dir_(cfg.models_dir ? cfg.models_dir : "./models") {
    AudioDspPipeline::Config dcfg{};
    dcfg.sample_rate = 16000;
    dcfg.native_aec_active = cfg.native_aec_active;
    dsp_ = AudioDspPipeline(dcfg);
}

Engine::~Engine() {
    stop_session();
    audio_thread_run_.store(false, std::memory_order_release);
    if (audio_thread_.joinable()) {
        audio_thread_.join();
    }
    if (scheduler_) {
        scheduler_->cancel_all();
    }
    tts_.unload();
    llm_.unload();
    translator_.unload();
    stt_.unload();
    vad_.unload();
    store_.close();
}

bool Engine::init(std::string* err) {
    state_.set_session(LL_SESSION_INITIALIZING);
    try {
        fs::create_directories(data_dir_);
        fs::create_directories(fs::path(data_dir_) / "voices");
        fs::create_directories(models_dir_);
    } catch (const std::exception& e) {
        if (err) *err = std::string("Failed to create local directories: ") + e.what();
        state_.set_session(LL_SESSION_ERROR);
        return false;
    }

    const auto caps = DeviceInfo::query_capabilities();
    const int32_t budget = (cfg_.memory_budget_mb > 0) ? cfg_.memory_budget_mb : caps.recommended_memory_budget_mb;
    const int32_t threads = (cfg_.max_cpu_threads > 0) ? cfg_.max_cpu_threads : std::max(2, caps.cpu_physical_cores / 2);

    scheduler_ = std::make_unique<InferenceScheduler>(threads, budget);

    std::string db_err;
    const std::string db_path = (fs::path(data_dir_) / "lingualive.db").string();
    if (!store_.open(db_path, &db_err)) {
        if (err) *err = "SQLite open failed: " + db_err;
        state_.set_session(LL_SESSION_ERROR);
        return false;
    }

    audio_thread_run_.store(true, std::memory_order_release);
    audio_thread_ = std::thread(&Engine::audio_worker_loop, this);

    state_.set_session(LL_SESSION_READY);
    return true;
}

ll_engine_metrics_t Engine::metrics() const {
    ll_engine_metrics_t m{};
    m.session_state = state_.session();
    m.audio_state = state_.audio();
    m.stt_state = state_.stt();
    m.translation_state = state_.translation();
    m.llm_state = state_.llm();
    m.tts_state = state_.tts();
    m.rss_bytes = DeviceInfo::current_rss_bytes();
    m.peak_rss_bytes = DeviceInfo::peak_rss_bytes();
    m.audio_frames_pushed = audio_frames_pushed_.load(std::memory_order_relaxed);
    m.audio_overruns = capture_ring_.overruns();
    m.last_stt_first_partial_ms = last_stt_ms_.load(std::memory_order_relaxed);
    m.last_translation_ms = last_trans_ms_.load(std::memory_order_relaxed);
    m.last_llm_ttft_ms = last_llm_ttft_ms_.load(std::memory_order_relaxed);
    m.last_tts_first_audio_ms = last_tts_first_ms_.load(std::memory_order_relaxed);
    m.thermal_state = scheduler_ ? scheduler_->thermal_state() : 0;
    return m;
}

std::string Engine::last_error() const {
    std::lock_guard<std::mutex> lock(config_mu_);
    return last_error_;
}

void Engine::set_last_error(const std::string& msg) {
    std::lock_guard<std::mutex> lock(config_mu_);
    last_error_ = msg;
}

bool Engine::is_safe_filename(const std::string& name) {
    if (name.empty() || name.size() > 128) return false;
    if (name.find("..") != std::string::npos || name.find('/') != std::string::npos || name.find('\\') != std::string::npos) {
        return false;
    }
    return true;
}

std::string Engine::mode_to_string(ll_conversation_mode_t mode) {
    switch (mode) {
        case LL_MODE_INTERPRETER: return "interpreter";
        case LL_MODE_LISTENING: return "listening";
        case LL_MODE_CONVERSATION_COPILOT: return "copilot";
        case LL_MODE_READ_MYSELF: return "read_myself";
        case LL_MODE_SPEAK_FOR_ME: return "speak_for_me";
        case LL_MODE_SPEAK_AS_ME: return "speak_as_me";
        case LL_MODE_CUSTOM_REPLY: return "custom_reply";
        case LL_MODE_LANGUAGE_COACH: return "language_coach";
    }
    return "copilot";
}

ll_status_t Engine::install_model(const std::string& model_id,
                                  const std::string& source_path,
                                  const std::string& expected_sha256) {
    if (!is_safe_filename(model_id) || source_path.empty()) {
        set_last_error("Invalid model_id or source_path");
        return LL_ERR_INVALID_ARG;
    }
    if (!fs::exists(source_path)) {
        set_last_error("Model source file not found: " + source_path);
        return LL_ERR_MODEL_NOT_FOUND;
    }
    if (!expected_sha256.empty()) {
        std::string actual;
        if (!Sha256::hash_file(source_path, actual) || actual != expected_sha256) {
            set_last_error("SHA-256 verification failed for " + source_path);
            return LL_ERR_MODEL_VERIFY_FAILED;
        }
    }
    try {
        const fs::path dst = fs::path(models_dir_) / fs::path(source_path).filename();
        if (fs::weakly_canonical(source_path) != fs::weakly_canonical(dst)) {
            fs::copy_file(source_path, dst, fs::copy_options::overwrite_existing);
        }
        return LL_OK;
    } catch (const std::exception& e) {
        set_last_error(std::string("Model install copy failed: ") + e.what());
        return LL_ERR_STORAGE_FAILED;
    }
}

ll_status_t Engine::load_model(ll_model_kind_t kind, const std::string& model_path) {
    if (model_path.empty() || !fs::exists(model_path)) {
        set_last_error("Model file not found: " + model_path);
        events_.emit(LL_EVENT_MODEL_ERROR, session_id_, "",
                     "{\"kind\":" + std::to_string(kind) + ",\"error\":\"file_not_found\"}");
        return LL_ERR_MODEL_NOT_FOUND;
    }

    events_.emit(LL_EVENT_MODEL_LOADING, session_id_, "",
                 "{\"kind\":" + std::to_string(kind) + ",\"path\":\"" + EventBus::escape_json(model_path) + "\"}");

    // Low-RAM (4 GB) sequential swapping guard: unload competing heavy model before loading new one
    if (cfg_.allow_low_ram_swapping && scheduler_ && scheduler_->memory_budget_mb() <= 2000) {
        if (kind == LL_MODEL_TTS_BASE && llm_.is_loaded()) {
            llm_.unload();
            events_.emit(LL_EVENT_MODEL_UNLOADED, session_id_, "", "{\"kind\":3,\"reason\":\"low_ram_budget\"}");
        } else if (kind == LL_MODEL_LLM && tts_.is_loaded()) {
            tts_.unload();
            events_.emit(LL_EVENT_MODEL_UNLOADED, session_id_, "", "{\"kind\":4,\"reason\":\"low_ram_budget\"}");
        }
    }

    std::string err;
    bool ok = false;
    const int32_t threads = scheduler_ ? scheduler_->recommended_inference_threads(TaskGroup::LLM) : 4;

    switch (kind) {
        case LL_MODEL_VAD:
            ok = vad_.load_model(model_path, 1, &err);
            break;
        case LL_MODEL_STT:
            ok = stt_.load_model(model_path, cfg_.use_gpu, &err);
            break;
        case LL_MODEL_TRANSLATION:
            ok = translator_.load_model(model_path, cfg_.use_gpu, threads, &err);
            break;
        case LL_MODEL_LLM:
            ok = llm_.load_model(model_path, 1024, cfg_.use_gpu, threads, &err);
            break;
        case LL_MODEL_TTS_BASE:
            tts_base_path_ = model_path;
            if (!tts_codec_path_.empty()) {
                ok = tts_.load_models(tts_base_path_, tts_codec_path_, cfg_.use_gpu, &err);
            } else {
                ok = true; // Wait for companion codec path
            }
            break;
        case LL_MODEL_TTS_CODEC:
            tts_codec_path_ = model_path;
            if (!tts_base_path_.empty()) {
                ok = tts_.load_models(tts_base_path_, tts_codec_path_, cfg_.use_gpu, &err);
            } else {
                ok = true; // Wait for base model path
            }
            break;
    }

    if (!ok) {
        set_last_error(err);
        events_.emit(LL_EVENT_MODEL_ERROR, session_id_, "",
                     "{\"kind\":" + std::to_string(kind) + ",\"error\":\"" + EventBus::escape_json(err) + "\"}");
        return LL_ERR_MODEL_LOAD_FAILED;
    }

    events_.emit(LL_EVENT_MODEL_READY, session_id_, "",
                 "{\"kind\":" + std::to_string(kind) + ",\"path\":\"" + EventBus::escape_json(model_path) + "\"}");
    return LL_OK;
}

ll_status_t Engine::unload_model(ll_model_kind_t kind) {
    switch (kind) {
        case LL_MODEL_VAD: vad_.unload(); break;
        case LL_MODEL_STT: stt_.unload(); break;
        case LL_MODEL_TRANSLATION: translator_.unload(); break;
        case LL_MODEL_LLM: llm_.unload(); break;
        case LL_MODEL_TTS_BASE:
        case LL_MODEL_TTS_CODEC:
            tts_.unload();
            tts_base_path_.clear();
            tts_codec_path_.clear();
            break;
    }
    events_.emit(LL_EVENT_MODEL_UNLOADED, session_id_, "", "{\"kind\":" + std::to_string(kind) + "}");
    return LL_OK;
}

ll_status_t Engine::start_session(const std::string& session_id_opt, std::string& out_session_id) {
    state_.set_session(LL_SESSION_STARTING);
    std::string sid = session_id_opt.empty() ? make_id("session", utterance_counter_.fetch_add(1) + 1) : session_id_opt;
    {
        std::lock_guard<std::mutex> lock(config_mu_);
        session_id_ = sid;
        rolling_stt_prompt_.clear();
        if (cfg_.save_history_default) {
            store_.create_session(sid, native_lang_, partner_lang_, mode_to_string(mode_), context_name_);
        }
    }
    capture_ring_.clear();
    dsp_.reset();
    vad_.reset_utterance();
    stt_.reset_stream_state();

    state_.set_audio(LL_AUDIO_LISTENING);
    state_.set_session(LL_SESSION_ACTIVE);
    out_session_id = sid;

    events_.emit(LL_EVENT_SESSION_STARTED, sid, "", "{}");
    events_.emit(LL_EVENT_AUDIO_STARTED, sid, "", "{\"listening\":true}");
    return LL_OK;
}

ll_status_t Engine::pause_session() {
    if (state_.session() != LL_SESSION_ACTIVE) return LL_ERR_INVALID_STATE;
    state_.set_audio(LL_AUDIO_PAUSED);
    state_.set_session(LL_SESSION_PAUSED);
    events_.emit(LL_EVENT_SESSION_PAUSED, session_id_, "", "{}");
    return LL_OK;
}

ll_status_t Engine::resume_session() {
    if (state_.session() != LL_SESSION_PAUSED && state_.session() != LL_SESSION_INTERRUPTED) {
        return LL_ERR_INVALID_STATE;
    }
    state_.set_audio(LL_AUDIO_LISTENING);
    state_.set_session(LL_SESSION_ACTIVE);
    events_.emit(LL_EVENT_SESSION_RESUMED, session_id_, "", "{}");
    return LL_OK;
}

ll_status_t Engine::stop_session() {
    if (state_.session() == LL_SESSION_ENDED || state_.session() == LL_SESSION_UNINITIALIZED) {
        return LL_OK;
    }
    state_.set_session(LL_SESSION_STOPPING);
    state_.set_audio(LL_AUDIO_IDLE);
    cancel_reply();
    tts_cancel();
    if (scheduler_) {
        scheduler_->cancel_all();
    }
    std::string sid;
    {
        std::lock_guard<std::mutex> lock(config_mu_);
        sid = session_id_;
    }
    state_.set_session(LL_SESSION_ENDED);
    events_.emit(LL_EVENT_SESSION_ENDED, sid, "", "{}");
    return LL_OK;
}

ll_status_t Engine::set_languages(const std::string& native_lang, const std::string& partner_lang) {
    if (native_lang.empty() || partner_lang.empty()) return LL_ERR_INVALID_ARG;
    std::lock_guard<std::mutex> lock(config_mu_);
    native_lang_ = native_lang;
    partner_lang_ = partner_lang;
    return LL_OK;
}

ll_status_t Engine::set_conversation_mode(ll_conversation_mode_t mode, const std::string& context_name) {
    std::lock_guard<std::mutex> lock(config_mu_);
    mode_ = mode;
    if (!context_name.empty()) context_name_ = context_name;
    return LL_OK;
}

void Engine::set_thermal_state(int32_t thermal_state) {
    if (scheduler_) scheduler_->set_thermal_state(thermal_state);
    if (thermal_state >= 2) {
        events_.emit(LL_EVENT_RESOURCE_THERMAL_WARNING, session_id_, "",
                     "{\"thermalState\":" + std::to_string(thermal_state) + "}");
    }
}

ll_status_t Engine::push_pcm(const float* samples, size_t n_samples, int32_t sample_rate) noexcept {
    if (!samples || n_samples == 0 || sample_rate <= 0) return LL_ERR_INVALID_ARG;
    capture_sr_.store(sample_rate, std::memory_order_relaxed);
    const size_t written = capture_ring_.push(samples, n_samples);
    audio_frames_pushed_.fetch_add(written, std::memory_order_relaxed);
    if (written < n_samples) {
        return LL_ERR_AUDIO_OVERRUN;
    }
    return LL_OK;
}

ll_status_t Engine::set_playback_reference(const float* samples, size_t n_samples, int32_t sample_rate) noexcept {
    if (!samples || n_samples == 0 || sample_rate <= 0) return LL_ERR_INVALID_ARG;
    playback_sr_.store(sample_rate, std::memory_order_relaxed);
    playback_ring_.push(samples, n_samples);
    return LL_OK;
}

void Engine::notify_audio_interruption(bool began) {
    if (began) {
        state_.set_audio(LL_AUDIO_INTERRUPTED);
        state_.set_session(LL_SESSION_INTERRUPTED);
        events_.emit(LL_EVENT_AUDIO_INTERRUPTED, session_id_, "", "{}");
    } else {
        state_.set_session(LL_SESSION_RECOVERING);
        dsp_.reset();
        state_.set_audio(LL_AUDIO_LISTENING);
        state_.set_session(LL_SESSION_ACTIVE);
        events_.emit(LL_EVENT_AUDIO_RECOVERED, session_id_, "", "{}");
    }
}

void Engine::notify_audio_device_changed(const std::string& device_name) {
    dsp_.reset();
    events_.emit(LL_EVENT_AUDIO_DEVICE_CHANGED, session_id_, "",
                 "{\"device\":\"" + EventBus::escape_json(device_name) + "\"}");
}

void Engine::audio_worker_loop() {
    constexpr size_t kFrame16k = 512;          // 32 ms @ 16 kHz (native Silero VAD frame size)
    constexpr size_t kPreRollSamples = 16000 / 3; // ~333 ms pre-roll buffer
    constexpr size_t kMaxUtteranceSamples = 16000 * 3 + 8000; // Auto-finalize every 3.5 s for low latency
    constexpr size_t kPartialStrideSamples = 9600;            // Emit incremental partial every 600 ms

    AudioResampler capture_resampler;
    AudioResampler playback_resampler;
    std::vector<float> raw_buf(2048);
    std::vector<float> ref_buf(2048);
    std::vector<float> pending_16k;
    std::vector<float> pre_roll;
    std::vector<float> utterance_pcm;
    std::vector<float> debug_ring_16k;
    debug_ring_16k.reserve(16000 * 10);
    size_t debug_frames_logged = 0;
    std::string active_utterance_id;
    size_t last_partial_len = 0;
    uint64_t last_overruns = 0;

    while (audio_thread_run_.load(std::memory_order_acquire)) {
        // Check for ring buffer overruns and surface explicit event (never silently drop audio)
        const uint64_t ov = capture_ring_.overruns();
        if (ov > last_overruns) {
            last_overruns = ov;
            events_.emit(LL_EVENT_AUDIO_OVERRUN, session_id_, active_utterance_id,
                         "{\"overruns\":" + std::to_string(ov) + "}");
        }

        // Pull playback reference for AEC
        const size_t n_ref = playback_ring_.pop(ref_buf.data(), ref_buf.size());
        if (n_ref > 0) {
            auto ref_16k = playback_resampler.process_stream(ref_buf.data(), n_ref,
                                                             playback_sr_.load(std::memory_order_relaxed), 16000);
            dsp_.feed_playback_reference(ref_16k.data(), ref_16k.size());
        }

        const size_t n_raw = capture_ring_.pop(raw_buf.data(), raw_buf.size());
        if (n_raw == 0) {
            std::this_thread::sleep_for(std::chrono::milliseconds(8));
            continue;
        }

        if (!state_.is_listening()) {
            continue;
        }

        auto chunk_16k = capture_resampler.process_stream(raw_buf.data(), n_raw,
                                                          capture_sr_.load(std::memory_order_relaxed), 16000);
        pending_16k.insert(pending_16k.end(), chunk_16k.begin(), chunk_16k.end());

        while (pending_16k.size() >= kFrame16k) {
            float frame[kFrame16k];
            std::memcpy(frame, pending_16k.data(), kFrame16k * sizeof(float));
            pending_16k.erase(pending_16k.begin(), pending_16k.begin() + kFrame16k);

            // DSP: High-pass + AEC (if native AEC off) + NS + AGC
            dsp_.process_capture(frame, kFrame16k);

            // Silero VAD
            const auto vad_res = vad_.process_frame_16k(frame, kFrame16k);

            // Keep rolling 8-second debug audio buffer & periodic RMS/VAD log (every ~2s)
            debug_ring_16k.insert(debug_ring_16k.end(), frame, frame + kFrame16k);
            if (debug_ring_16k.size() > 16000 * 8) {
                debug_ring_16k.erase(debug_ring_16k.begin(), debug_ring_16k.begin() + 16000 * 2);
            }
            if (++debug_frames_logged % 64 == 0) {
                ll_debug_log("[LL-AUDIO] sr_in=%d rms=%.4f vad_prob=%.2f in_speech=%d",
                             capture_sr_.load(std::memory_order_relaxed),
                             dsp_.last_rms(), vad_res.speech_prob, vad_res.is_speech ? 1 : 0);
                ll_dump_debug_wav_16k(debug_ring_16k);
            }

            // Update pre-roll ring when not speaking
            if (!vad_res.is_speech && !vad_res.speech_ended) {
                pre_roll.insert(pre_roll.end(), frame, frame + kFrame16k);
                if (pre_roll.size() > kPreRollSamples) {
                    pre_roll.erase(pre_roll.begin(), pre_roll.begin() + (pre_roll.size() - kPreRollSamples));
                }
            }

            if (vad_res.speech_started) {
                ll_debug_log("[LL-VAD] speech_started prob=%.2f", vad_res.speech_prob);
                // Barge-in: if TTS is playing and user/partner speaks, interrupt TTS without stopping mic
                if (state_.tts() == LL_TTS_PLAYING && cfg_.barge_in_policy == LL_BARGE_IN_CANCEL) {
                    tts_cancel();
                }

                active_utterance_id = make_id("utt", utterance_counter_.fetch_add(1) + 1);
                utterance_pcm = pre_roll;
                utterance_pcm.insert(utterance_pcm.end(), frame, frame + kFrame16k);
                last_partial_len = 0;

                events_.emit(LL_EVENT_SPEECH_STARTED, session_id_, active_utterance_id,
                             "{\"vadProb\":" + std::to_string(vad_res.speech_prob) + "}");
            } else if (vad_res.is_speech) {
                utterance_pcm.insert(utterance_pcm.end(), frame, frame + kFrame16k);

                // Emit incremental partial STT every ~1 second
                if (utterance_pcm.size() - last_partial_len >= kPartialStrideSamples && stt_.is_loaded()) {
                    last_partial_len = utterance_pcm.size();
                    auto pcm_copy = utterance_pcm;
                    auto uid = active_utterance_id;
                    scheduler_->submit(TaskPriority::HIGHEST, TaskGroup::STT,
                                       [this, pcm = std::move(pcm_copy), uid = std::move(uid)](const std::atomic<bool>& cancelled) mutable {
                                           if (!cancelled.load(std::memory_order_acquire)) {
                                               handle_utterance_audio(std::move(pcm), std::move(uid), false);
                                           }
                                       });
                }

                // Force segment split if continuous speech exceeds 15 s
                if (utterance_pcm.size() >= kMaxUtteranceSamples) {
                    auto pcm_copy = std::move(utterance_pcm);
                    auto uid = active_utterance_id;
                    utterance_pcm.clear();
                    last_partial_len = 0;
                    active_utterance_id = make_id("utt", utterance_counter_.fetch_add(1) + 1);
                    scheduler_->submit(TaskPriority::HIGHEST, TaskGroup::STT,
                                       [this, pcm = std::move(pcm_copy), uid = std::move(uid)](const std::atomic<bool>& cancelled) mutable {
                                           if (!cancelled.load(std::memory_order_acquire)) {
                                               handle_utterance_audio(std::move(pcm), std::move(uid), true);
                                           }
                                       });
                }
            }

            if (vad_res.speech_ended && !utterance_pcm.empty()) {
                ll_debug_log("[LL-VAD] speech_ended utt=%s samples=%zu (%.2fs)",
                             active_utterance_id.c_str(), utterance_pcm.size(),
                             static_cast<double>(utterance_pcm.size()) / 16000.0);
                ll_dump_debug_wav_16k(utterance_pcm);
                events_.emit(LL_EVENT_SPEECH_ENDED, session_id_, active_utterance_id, "{}");
                auto pcm_final = std::move(utterance_pcm);
                auto uid = active_utterance_id;
                utterance_pcm.clear();
                pre_roll.clear();
                last_partial_len = 0;

                if (stt_.is_loaded()) {
                    scheduler_->submit(TaskPriority::HIGHEST, TaskGroup::STT,
                                       [this, pcm = std::move(pcm_final), uid = std::move(uid)](const std::atomic<bool>& cancelled) mutable {
                                           if (!cancelled.load(std::memory_order_acquire)) {
                                               handle_utterance_audio(std::move(pcm), std::move(uid), true);
                                           }
                                       });
                }
            }
        }
    }
}

void Engine::handle_utterance_audio(std::vector<float> pcm_16k, std::string utterance_id, bool is_final) {
    state_.set_stt(is_final ? LL_STT_FINALIZING : LL_STT_RECOGNIZING);

    std::string sid, nat_lang, ptr_lang, prompt, ctx_name;
    ll_conversation_mode_t mode;
    {
        std::lock_guard<std::mutex> lock(config_mu_);
        sid = session_id_;
        nat_lang = native_lang_;
        ptr_lang = partner_lang_;
        prompt = rolling_stt_prompt_;
        ctx_name = context_name_;
        mode = mode_;
    }

    SttEngine::TranscriptResult stt_res{};
    std::string err;
    const int32_t stt_threads = scheduler_->recommended_inference_threads(TaskGroup::STT);
    const bool ok = stt_.transcribe(pcm_16k.data(), pcm_16k.size(), "auto", prompt, stt_threads, is_final, nullptr, stt_res, &err);
    state_.set_stt(LL_STT_IDLE);

    if (!ok || stt_res.text.empty()) {
        if (!ok) {
            ll_debug_log("[LL-STT] error utt=%s: %s", utterance_id.c_str(), err.c_str());
        }
        return;
    }

    last_stt_ms_.store(stt_res.latency_ms, std::memory_order_relaxed);
    const std::string detected = stt_res.detected_language.empty() ? ptr_lang : stt_res.detected_language;
    ll_debug_log("[LL-STT] %s utt=%s lang=%s (%.1f ms): %s",
                 is_final ? "FINAL" : "PARTIAL", utterance_id.c_str(), detected.c_str(),
                 stt_res.latency_ms, stt_res.text.c_str());

    const std::string payload = "{\"text\":\"" + EventBus::escape_json(stt_res.text) +
                                "\",\"stablePrefix\":\"" + EventBus::escape_json(stt_res.stable_prefix) +
                                "\",\"language\":\"" + EventBus::escape_json(detected) +
                                "\",\"latencyMs\":" + std::to_string(stt_res.latency_ms) + "}";

    if (!is_final) {
        events_.emit(LL_EVENT_STT_PARTIAL, sid, utterance_id, payload);
        if (!stt_res.stable_prefix.empty()) {
            events_.emit(LL_EVENT_STT_STABLE, sid, utterance_id, payload);
        }
        return;
    }

    // Final transcript
    events_.emit(LL_EVENT_LANGUAGE_DETECTED, sid, utterance_id,
                 "{\"language\":\"" + EventBus::escape_json(detected) + "\"}");
    events_.emit(LL_EVENT_STT_FINAL, sid, utterance_id, payload);

    {
        std::lock_guard<std::mutex> lock(config_mu_);
        // Keep short rolling context (last <= 120 chars)
        rolling_stt_prompt_ = stt_res.text.size() > 120 ? stt_res.text.substr(stt_res.text.size() - 120) : stt_res.text;
    }

    // Arbitrary input language routing:
    // - If partner speaks ANY foreign language (detected != nat_lang):
    //     1) Always translate into user's single target language (nat_lang).
    //     2) Remember partner's latest language (partner_lang_ = detected).
    //     3) Generate Smart Reply suggestions in the partner's detected input language!
    // - If user speaks their own language (detected == nat_lang):
    //     Translate into partner's current language (ptr_lang).
    const bool is_native_speaker = (detected == nat_lang);
    const std::string src_lang = detected;
    const std::string tgt_lang = is_native_speaker ? ptr_lang : nat_lang;
    const std::string reply_target_lang = is_native_speaker ? ptr_lang : detected;
    const std::string speaker_label = is_native_speaker ? "user" : "partner";

    if (!is_native_speaker && !detected.empty()) {
        std::lock_guard<std::mutex> lock(config_mu_);
        partner_lang_ = detected;
    }

    // Schedule Translation (HIGH priority)
    scheduler_->submit(TaskPriority::HIGH, TaskGroup::TRANSLATION,
                       [this, sid, utterance_id, text = stt_res.text, src_lang, tgt_lang, speaker_label,
                        is_native_speaker, mode, nat_lang, reply_target_lang, ctx_name](const std::atomic<bool>& cancelled) {
                           if (cancelled.load(std::memory_order_acquire)) return;
                           state_.set_translation(LL_TRANSLATION_TRANSLATING);
                           std::string translated;
                           double lat_ms = 0.0;
                           std::string terr;
                           const int32_t t_threads = scheduler_->recommended_inference_threads(TaskGroup::TRANSLATION);
                           const bool tok = translator_.translate(text, src_lang, tgt_lang, &store_, &llm_,
                                                                  t_threads, &cancelled, translated, lat_ms, &terr);
                           state_.set_translation(LL_TRANSLATION_IDLE);
                           if (!tok) {
                               ll_debug_log("[LL-TRANS] error utt=%s: %s", utterance_id.c_str(), terr.c_str());
                               return;
                           }
                           ll_debug_log("[LL-TRANS] %s->%s utt=%s (%.1f ms): %s",
                                        src_lang.c_str(), tgt_lang.c_str(), utterance_id.c_str(),
                                        lat_ms, translated.c_str());

                           last_trans_ms_.store(lat_ms, std::memory_order_relaxed);
                           events_.emit(LL_EVENT_TRANSLATION_FINAL, sid, utterance_id,
                                        "{\"sourceText\":\"" + EventBus::escape_json(text) +
                                            "\",\"translatedText\":\"" + EventBus::escape_json(translated) +
                                            "\",\"sourceLang\":\"" + EventBus::escape_json(src_lang) +
                                            "\",\"targetLang\":\"" + EventBus::escape_json(tgt_lang) +
                                            "\",\"speaker\":\"" + speaker_label +
                                            "\",\"latencyMs\":" + std::to_string(lat_ms) + "}");

                           if (cfg_.save_history_default) {
                               UtteranceRecord rec{};
                               rec.id = utterance_id;
                               rec.session_id = sid;
                               rec.speaker = speaker_label;
                               rec.source_lang = src_lang;
                               rec.target_lang = tgt_lang;
                               rec.original_text = text;
                               rec.translated_text = translated;
                               store_.add_utterance(rec);
                           }

                           // Trigger Smart Reply in the partner's detected input language
                           if (!is_native_speaker && mode == LL_MODE_CONVERSATION_COPILOT &&
                               llm_.is_loaded() && SmartReplyEngine::should_trigger_reply(text)) {
                               // Cancel any stale in-flight reply for an older utterance
                               cancel_reply();
                               scheduler_->submit(TaskPriority::NORMAL, TaskGroup::LLM,
                                                  [this, sid, utterance_id, text, translated, nat_lang, reply_target_lang, ctx_name](const std::atomic<bool>& llm_cancel) {
                                                      if (llm_cancel.load(std::memory_order_acquire)) return;
                                                      state_.set_llm(LL_LLM_GENERATING);
                                                      events_.emit(LL_EVENT_REPLY_GENERATING, sid, utterance_id, "{}");
                                                      std::string reply_json;
                                                      double ttft = 0.0;
                                                      std::string lerr;
                                                      const int32_t l_threads = scheduler_->recommended_inference_threads(TaskGroup::LLM);
                                                      const bool lok = SmartReplyEngine::generate_suggestions(
                                                          llm_, &translator_, &store_, utterance_id, text, translated, nat_lang, reply_target_lang,
                                                          ctx_name, "", l_threads, &llm_cancel, reply_json, ttft, &lerr);
                                                      state_.set_llm(llm_cancel.load() ? LL_LLM_CANCELLED : LL_LLM_IDLE);
                                                      if (llm_cancel.load()) {
                                                          events_.emit(LL_EVENT_REPLY_CANCELLED, sid, utterance_id, "{}");
                                                      } else if (lok) {
                                                          last_llm_ttft_ms_.store(ttft, std::memory_order_relaxed);
                                                          ll_debug_log("[LL-REPLY] target=%s utt=%s (TTFT %.1f ms): %s",
                                                                       reply_target_lang.c_str(), utterance_id.c_str(), ttft, reply_json.c_str());
                                                          events_.emit(LL_EVENT_REPLY_COMPLETED, sid, utterance_id, reply_json);
                                                      }
                                                  });
                           }
                       });
}

ll_status_t Engine::translate_text(const std::string& text,
                                   const std::string& source_lang,
                                   const std::string& target_lang,
                                   std::string& out_text) {
    state_.set_translation(LL_TRANSLATION_TRANSLATING);
    double lat = 0.0;
    std::string err;
    const int32_t threads = scheduler_ ? scheduler_->recommended_inference_threads(TaskGroup::TRANSLATION) : 4;
    const bool ok = translator_.translate(text, source_lang, target_lang, &store_, &llm_,
                                          threads, nullptr, out_text, lat, &err);
    state_.set_translation(LL_TRANSLATION_IDLE);
    if (!ok) {
        set_last_error(err);
        return LL_ERR_INFERENCE_FAILED;
    }
    last_trans_ms_.store(lat, std::memory_order_relaxed);
    return LL_OK;
}

ll_status_t Engine::generate_reply(const std::string& utterance_id,
                                   const std::string& partner_text,
                                   const std::string& context_hint,
                                   std::string& out_json) {
    reply_cancel_flag_.store(false, std::memory_order_release);
    std::string nat_lang, ptr_lang, ctx_name;
    {
        std::lock_guard<std::mutex> lock(config_mu_);
        nat_lang = native_lang_;
        ptr_lang = partner_lang_;
        ctx_name = context_name_;
    }

    state_.set_llm(LL_LLM_GENERATING);
    events_.emit(LL_EVENT_REPLY_GENERATING, session_id_, utterance_id, "{}");

    double ttft = 0.0;
    std::string err;
    const int32_t threads = scheduler_ ? scheduler_->recommended_inference_threads(TaskGroup::LLM) : 3;
    const bool ok = SmartReplyEngine::generate_suggestions(
        llm_, &translator_, &store_, utterance_id, partner_text, "", nat_lang, ptr_lang,
        ctx_name, context_hint, threads, &reply_cancel_flag_, out_json, ttft, &err);

    if (reply_cancel_flag_.load(std::memory_order_acquire)) {
        state_.set_llm(LL_LLM_CANCELLED);
        events_.emit(LL_EVENT_REPLY_CANCELLED, session_id_, utterance_id, "{}");
        return LL_ERR_CANCELLED;
    }
    state_.set_llm(LL_LLM_IDLE);
    if (!ok) {
        set_last_error(err);
        return LL_ERR_INFERENCE_FAILED;
    }
    last_llm_ttft_ms_.store(ttft, std::memory_order_relaxed);
    events_.emit(LL_EVENT_REPLY_COMPLETED, session_id_, utterance_id, out_json);
    return LL_OK;
}

void Engine::cancel_reply() {
    reply_cancel_flag_.store(true, std::memory_order_release);
    if (scheduler_) scheduler_->cancel_group(TaskGroup::LLM);
}

ll_status_t Engine::create_voice_profile(const std::string& name,
                                         const float* ref_pcm_24k,
                                         size_t n_samples,
                                         const std::string& ref_transcript,
                                         const std::string& ref_lang,
                                         bool consent_confirmed,
                                         std::string& out_profile_id) {
    if (!consent_confirmed) {
        set_last_error("User consent confirmation is required to create a personal voice profile");
        return LL_ERR_PERMISSION_DENIED;
    }
    if (name.empty() || !ref_pcm_24k || n_samples == 0) {
        set_last_error("Invalid voice profile parameters");
        return LL_ERR_INVALID_ARG;
    }

    TtsEngine::VoiceRefData ref_data{};
    std::string err;
    if (!tts_.extract_voice_profile(ref_pcm_24k, n_samples, ref_transcript, ref_data, &err)) {
        set_last_error(err);
        return LL_ERR_INFERENCE_FAILED;
    }

    const std::string pid = make_id("voice", utterance_counter_.fetch_add(1) + 1);
    const std::string rvq_path = (fs::path(data_dir_) / "voices" / (pid + ".llvr")).string();
    if (!TtsEngine::save_voice_ref(rvq_path, ref_data)) {
        set_last_error("Failed to save voice profile RVQ cache");
        return LL_ERR_STORAGE_FAILED;
    }

    VoiceProfileRecord rec{};
    rec.id = pid;
    rec.name = name;
    rec.ref_lang = ref_lang.empty() ? "vi" : ref_lang;
    rec.ref_transcript = ref_transcript;
    rec.rvq_file_path = rvq_path;
    if (!store_.save_voice_profile(rec)) {
        set_last_error("Failed to save voice profile metadata to SQLite");
        return LL_ERR_STORAGE_FAILED;
    }

    out_profile_id = pid;
    events_.emit(LL_EVENT_VOICE_CREATED, session_id_, "",
                 "{\"profileId\":\"" + EventBus::escape_json(pid) + "\",\"name\":\"" + EventBus::escape_json(name) + "\"}");
    return LL_OK;
}

ll_status_t Engine::delete_voice_profile(const std::string& profile_id) {
    std::string rvq_path;
    if (!store_.delete_voice_profile(profile_id, &rvq_path)) {
        return LL_ERR_STORAGE_FAILED;
    }
    if (!rvq_path.empty()) {
        std::error_code ec;
        fs::remove(rvq_path, ec);
    }
    {
        std::lock_guard<std::mutex> lock(config_mu_);
        if (selected_voice_profile_id_ == profile_id) {
            selected_voice_profile_id_.clear();
        }
    }
    events_.emit(LL_EVENT_VOICE_DELETED, session_id_, "",
                 "{\"profileId\":\"" + EventBus::escape_json(profile_id) + "\"}");
    return LL_OK;
}

ll_status_t Engine::select_voice_profile(const std::string& profile_id) {
    std::lock_guard<std::mutex> lock(config_mu_);
    selected_voice_profile_id_ = profile_id;
    return LL_OK;
}

std::string Engine::list_voice_profiles_json() {
    auto list = store_.list_voice_profiles();
    std::ostringstream os;
    os << "[";
    for (size_t i = 0; i < list.size(); ++i) {
        if (i > 0) os << ",";
        os << "{\"id\":\"" << EventBus::escape_json(list[i].id) << "\","
           << "\"name\":\"" << EventBus::escape_json(list[i].name) << "\","
           << "\"refLang\":\"" << EventBus::escape_json(list[i].ref_lang) << "\","
           << "\"createdAtMs\":" << list[i].created_at_ms << "}";
    }
    os << "]";
    return os.str();
}

bool Engine::load_cached_voice_ref(const std::string& profile_id, TtsEngine::VoiceRefData& out_ref) {
    if (profile_id.empty()) return false;
    VoiceProfileRecord rec{};
    if (!store_.get_voice_profile(profile_id, rec)) return false;
    return TtsEngine::load_voice_ref(rec.rvq_file_path, out_ref);
}

ll_status_t Engine::tts_generate(const std::string& text,
                                 const std::string& lang,
                                 const std::string& voice_profile_id,
                                 float speed,
                                 TtsEngine::SynthResult& out_audio) {
    tts_cancel_flag_.store(false, std::memory_order_release);
    TtsEngine::VoiceRefData ref{};
    const TtsEngine::VoiceRefData* ref_ptr = nullptr;
    if (!voice_profile_id.empty() && load_cached_voice_ref(voice_profile_id, ref)) {
        ref_ptr = &ref;
    }

    state_.set_tts(LL_TTS_GENERATING);
    events_.emit(LL_EVENT_TTS_GENERATING, session_id_, "",
                 "{\"lang\":\"" + EventBus::escape_json(lang) + "\",\"personalVoice\":" + (ref_ptr ? "true" : "false") + "}");

    std::string err;
    const bool ok = tts_.synthesize(text, lang, ref_ptr, speed, &tts_cancel_flag_, nullptr, out_audio, &err);
    state_.set_tts(out_audio.cancelled ? LL_TTS_INTERRUPTED : LL_TTS_IDLE);

    if (out_audio.cancelled) {
        events_.emit(LL_EVENT_TTS_INTERRUPTED, session_id_, "", "{}");
        return LL_ERR_CANCELLED;
    }
    if (!ok) {
        set_last_error(err);
        return LL_ERR_INFERENCE_FAILED;
    }
    last_tts_first_ms_.store(out_audio.first_audio_ms, std::memory_order_relaxed);
    events_.emit(LL_EVENT_TTS_COMPLETED, session_id_, "",
                 "{\"samples\":" + std::to_string(out_audio.pcm_24k.size()) +
                     ",\"latencyMs\":" + std::to_string(out_audio.total_ms) + "}");
    return LL_OK;
}

ll_status_t Engine::tts_play(const std::string& text,
                             const std::string& lang,
                             const std::string& voice_profile_id,
                             float speed,
                             ll_tts_pcm_callback_t cb,
                             void* user_data) {
    tts_cancel_flag_.store(false, std::memory_order_release);
    TtsEngine::VoiceRefData ref{};
    const TtsEngine::VoiceRefData* ref_ptr = nullptr;
    if (!voice_profile_id.empty() && load_cached_voice_ref(voice_profile_id, ref)) {
        ref_ptr = &ref;
    }

    state_.set_tts(LL_TTS_GENERATING);
    events_.emit(LL_EVENT_TTS_GENERATING, session_id_, "",
                 "{\"lang\":\"" + EventBus::escape_json(lang) + "\",\"personalVoice\":" + (ref_ptr ? "true" : "false") + "}");

    bool announced_playing = false;
    TtsEngine::SynthResult res{};
    std::string err;
    const bool ok = tts_.synthesize(
        text, lang, ref_ptr, speed, &tts_cancel_flag_,
        [&](const float* samples, size_t n_samples, int32_t sr) -> bool {
            if (!announced_playing) {
                announced_playing = true;
                state_.set_tts(LL_TTS_PLAYING);
                events_.emit(LL_EVENT_TTS_PLAYING, session_id_, "",
                             "{\"aiGeneratedAudio\":true,\"personalVoice\":" + std::string(ref_ptr ? "true" : "false") + "}");
            }
            // Feed generated TTS audio back to AEC playback reference to prevent echo loops
            set_playback_reference(samples, n_samples, sr);
            if (cb) {
                return cb(samples, n_samples, sr, user_data);
            }
            return true;
        },
        res, &err);

    if (res.cancelled) {
        state_.set_tts(LL_TTS_INTERRUPTED);
        events_.emit(LL_EVENT_TTS_INTERRUPTED, session_id_, "", "{}");
        return LL_ERR_CANCELLED;
    }
    state_.set_tts(LL_TTS_IDLE);
    if (!ok) {
        set_last_error(err);
        return LL_ERR_INFERENCE_FAILED;
    }
    last_tts_first_ms_.store(res.first_audio_ms, std::memory_order_relaxed);
    events_.emit(LL_EVENT_TTS_COMPLETED, session_id_, "",
                 "{\"firstAudioMs\":" + std::to_string(res.first_audio_ms) +
                     ",\"totalMs\":" + std::to_string(res.total_ms) + "}");
    return LL_OK;
}

void Engine::tts_cancel() {
    tts_cancel_flag_.store(true, std::memory_order_release);
    if (scheduler_) scheduler_->cancel_group(TaskGroup::TTS);
}

} // namespace lingualive
