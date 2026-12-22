#pragma once

#include "lingualive.h"
#include "lingualive/device_info.hpp"
#include "lingualive/dsp_pipeline.hpp"
#include "lingualive/event_bus.hpp"
#include "lingualive/llm_engine.hpp"
#include "lingualive/resampler.hpp"
#include "lingualive/ring_buffer.hpp"
#include "lingualive/scheduler.hpp"
#include "lingualive/sha256.hpp"
#include "lingualive/smart_reply_engine.hpp"
#include "lingualive/sqlite_store.hpp"
#include "lingualive/state_machine.hpp"
#include "lingualive/stt_engine.hpp"
#include "lingualive/translation_engine.hpp"
#include "lingualive/tts_engine.hpp"
#include "lingualive/vad_engine.hpp"

#include <atomic>
#include <filesystem>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

namespace lingualive {

class Engine {
public:
    explicit Engine(const ll_engine_config_t& cfg);
    ~Engine();

    bool init(std::string* err);

    // Metrics & errors
    ll_engine_metrics_t metrics() const;
    std::string last_error() const;
    void set_last_error(const std::string& msg);

    // Model management
    ll_status_t install_model(const std::string& model_id, const std::string& source_path, const std::string& expected_sha256);
    ll_status_t load_model(ll_model_kind_t kind, const std::string& model_path);
    ll_status_t unload_model(ll_model_kind_t kind);

    // Session lifecycle
    ll_status_t start_session(const std::string& session_id_opt, std::string& out_session_id);
    ll_status_t pause_session();
    ll_status_t resume_session();
    ll_status_t stop_session();

    ll_status_t set_languages(const std::string& native_lang, const std::string& partner_lang);
    ll_status_t set_conversation_mode(ll_conversation_mode_t mode, const std::string& context_name);
    void set_thermal_state(int32_t thermal_state);

    // Realtime audio ingestion (RT-safe, lock-free)
    ll_status_t push_pcm(const float* samples, size_t n_samples, int32_t sample_rate) noexcept;
    ll_status_t set_playback_reference(const float* samples, size_t n_samples, int32_t sample_rate) noexcept;
    void notify_audio_interruption(bool began);
    void notify_audio_device_changed(const std::string& device_name);

    // On-demand Translation & Smart Reply
    ll_status_t translate_text(const std::string& text,
                               const std::string& source_lang,
                               const std::string& target_lang,
                               std::string& out_text);
    ll_status_t generate_reply(const std::string& utterance_id,
                               const std::string& partner_text,
                               const std::string& context_hint,
                               std::string& out_json);
    void cancel_reply();

    // Voice profiles & TTS
    ll_status_t create_voice_profile(const std::string& name,
                                     const float* ref_pcm_24k,
                                     size_t n_samples,
                                     const std::string& ref_transcript,
                                     const std::string& ref_lang,
                                     bool consent_confirmed,
                                     std::string& out_profile_id);
    ll_status_t delete_voice_profile(const std::string& profile_id);
    ll_status_t select_voice_profile(const std::string& profile_id);
    std::string list_voice_profiles_json();

    ll_status_t tts_generate(const std::string& text,
                             const std::string& lang,
                             const std::string& voice_profile_id,
                             float speed,
                             TtsEngine::SynthResult& out_audio);
    ll_status_t tts_play(const std::string& text,
                         const std::string& lang,
                         const std::string& voice_profile_id,
                         float speed,
                         ll_tts_pcm_callback_t cb,
                         void* user_data);
    void tts_cancel();

    // Knowledge & History
    SqliteStore& store() { return store_; }
    EventBus& events() { return events_; }

private:
    void audio_worker_loop();
    void handle_utterance_audio(std::vector<float> pcm_16k, std::string utterance_id, bool is_final);
    bool load_cached_voice_ref(const std::string& profile_id, TtsEngine::VoiceRefData& out_ref);
    static bool is_safe_filename(const std::string& name);
    static std::string mode_to_string(ll_conversation_mode_t mode);

    ll_engine_config_t cfg_{};
    std::string data_dir_;
    std::string models_dir_;

    EngineStateMachine state_;
    EventBus events_;
    SqliteStore store_;
    std::unique_ptr<InferenceScheduler> scheduler_;

    AudioRingBuffer capture_ring_{16000 * 8};   // 8 seconds lock-free capture buffer
    AudioRingBuffer playback_ring_{16000 * 4};  // 4 seconds lock-free playback reference
    std::atomic<int32_t> capture_sr_{16000};
    std::atomic<int32_t> playback_sr_{24000};
    std::atomic<uint64_t> audio_frames_pushed_{0};

    AudioDspPipeline dsp_;
    VadEngine vad_;
    SttEngine stt_;
    TranslationEngine translator_;
    LlamaEngine llm_;
    TtsEngine tts_;

    std::string tts_base_path_;
    std::string tts_codec_path_;

    mutable std::mutex config_mu_;
    std::string session_id_;
    std::string native_lang_ = "vi";
    std::string partner_lang_ = "en";
    ll_conversation_mode_t mode_ = LL_MODE_CONVERSATION_COPILOT;
    std::string context_name_ = "everyday";
    std::string selected_voice_profile_id_;
    std::string rolling_stt_prompt_;
    std::string last_error_;

    std::atomic<uint64_t> utterance_counter_{0};
    std::atomic<bool> audio_thread_run_{false};
    std::thread audio_thread_;

    // Telemetry
    std::atomic<double> last_stt_ms_{0.0};
    std::atomic<double> last_trans_ms_{0.0};
    std::atomic<double> last_llm_ttft_ms_{0.0};
    std::atomic<double> last_tts_first_ms_{0.0};
    std::atomic<bool> tts_cancel_flag_{false};
    std::atomic<bool> reply_cancel_flag_{false};
};

} // namespace lingualive
