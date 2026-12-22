#ifndef LINGUALIVE_C_API_H
#define LINGUALIVE_C_API_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#if defined(_WIN32) || defined(__CYGWIN__)
#  if defined(LL_STATIC)
#    define LL_API
#  elif defined(LL_BUILD_SHARED)
#    define LL_API __declspec(dllexport)
#  else
#    define LL_API __declspec(dllimport)
#  endif
#elif defined(__GNUC__) || defined(__clang__)
#  define LL_API __attribute__((visibility("default")))
#else
#  define LL_API
#endif

#define LL_ABI_VERSION 1

/* =========================================================================
 * Status / Error Codes
 * ========================================================================= */
typedef enum ll_status {
    LL_OK                       = 0,
    LL_ERR_INVALID_ARG          = -1,
    LL_ERR_ABI_MISMATCH         = -2,
    LL_ERR_NOT_INITIALIZED      = -3,
    LL_ERR_INVALID_STATE        = -4,
    LL_ERR_MODEL_NOT_FOUND      = -5,
    LL_ERR_MODEL_VERIFY_FAILED  = -6,
    LL_ERR_MODEL_LOAD_FAILED    = -7,
    LL_ERR_OUT_OF_MEMORY        = -8,
    LL_ERR_RUNTIME_UNAVAILABLE  = -9,
    LL_ERR_INFERENCE_FAILED     = -10,
    LL_ERR_CANCELLED            = -11,
    LL_ERR_STORAGE_FAILED       = -12,
    LL_ERR_AUDIO_OVERRUN        = -13,
    LL_ERR_PERMISSION_DENIED    = -14,
    LL_ERR_INTERNAL             = -99
} ll_status_t;

/* =========================================================================
 * Session & Independent Pipeline States (Section 20)
 * ========================================================================= */
typedef enum ll_session_state {
    LL_SESSION_UNINITIALIZED = 0,
    LL_SESSION_INITIALIZING  = 1,
    LL_SESSION_READY         = 2,
    LL_SESSION_STARTING      = 3,
    LL_SESSION_ACTIVE        = 4,
    LL_SESSION_PAUSED        = 5,
    LL_SESSION_INTERRUPTED   = 6,
    LL_SESSION_RECOVERING    = 7,
    LL_SESSION_STOPPING      = 8,
    LL_SESSION_ENDED         = 9,
    LL_SESSION_ERROR         = 10
} ll_session_state_t;

typedef enum ll_audio_state {
    LL_AUDIO_IDLE        = 0,
    LL_AUDIO_LISTENING   = 1,
    LL_AUDIO_PAUSED      = 2,
    LL_AUDIO_INTERRUPTED = 3
} ll_audio_state_t;

typedef enum ll_stt_state {
    LL_STT_IDLE        = 0,
    LL_STT_RECOGNIZING = 1,
    LL_STT_FINALIZING  = 2
} ll_stt_state_t;

typedef enum ll_translation_state {
    LL_TRANSLATION_IDLE        = 0,
    LL_TRANSLATION_TRANSLATING = 1
} ll_translation_state_t;

typedef enum ll_llm_state {
    LL_LLM_IDLE       = 0,
    LL_LLM_GENERATING = 1,
    LL_LLM_CANCELLED  = 2
} ll_llm_state_t;

typedef enum ll_tts_state {
    LL_TTS_IDLE        = 0,
    LL_TTS_GENERATING  = 1,
    LL_TTS_PLAYING     = 2,
    LL_TTS_INTERRUPTED = 3
} ll_tts_state_t;

/* =========================================================================
 * Conversation Modes & Contexts (Section 13)
 * ========================================================================= */
typedef enum ll_conversation_mode {
    LL_MODE_INTERPRETER          = 0,
    LL_MODE_LISTENING            = 1,
    LL_MODE_CONVERSATION_COPILOT = 2,
    LL_MODE_READ_MYSELF          = 3,
    LL_MODE_SPEAK_FOR_ME         = 4,
    LL_MODE_SPEAK_AS_ME          = 5,
    LL_MODE_CUSTOM_REPLY         = 6,
    LL_MODE_LANGUAGE_COACH       = 7
} ll_conversation_mode_t;

typedef enum ll_model_kind {
    LL_MODEL_VAD         = 0,
    LL_MODEL_STT         = 1,
    LL_MODEL_TRANSLATION = 2,
    LL_MODEL_LLM         = 3,
    LL_MODEL_TTS_BASE    = 4,
    LL_MODEL_TTS_CODEC   = 5
} ll_model_kind_t;

typedef enum ll_barge_in_policy {
    LL_BARGE_IN_DUCK   = 0,
    LL_BARGE_IN_PAUSE  = 1,
    LL_BARGE_IN_CANCEL = 2
} ll_barge_in_policy_t;

/* =========================================================================
 * Event Types (Section 19)
 * ========================================================================= */
typedef enum ll_event_type {
    LL_EVENT_SESSION_STARTED         = 100,
    LL_EVENT_SESSION_PAUSED          = 101,
    LL_EVENT_SESSION_RESUMED         = 102,
    LL_EVENT_SESSION_ENDED           = 103,

    LL_EVENT_AUDIO_STARTED           = 200,
    LL_EVENT_AUDIO_INTERRUPTED       = 201,
    LL_EVENT_AUDIO_RECOVERED         = 202,
    LL_EVENT_AUDIO_OVERRUN           = 203,
    LL_EVENT_AUDIO_DEVICE_CHANGED    = 204,

    LL_EVENT_SPEECH_STARTED          = 300,
    LL_EVENT_SPEECH_ENDED            = 301,

    LL_EVENT_STT_PARTIAL             = 400,
    LL_EVENT_STT_STABLE              = 401,
    LL_EVENT_STT_FINAL               = 402,

    LL_EVENT_LANGUAGE_DETECTED       = 500,
    LL_EVENT_SPEAKER_CHANGED         = 501,

    LL_EVENT_TRANSLATION_PARTIAL     = 600,
    LL_EVENT_TRANSLATION_FINAL       = 601,

    LL_EVENT_REPLY_GENERATING        = 700,
    LL_EVENT_REPLY_UPDATED           = 701,
    LL_EVENT_REPLY_COMPLETED         = 702,
    LL_EVENT_REPLY_CANCELLED         = 703,

    LL_EVENT_TTS_GENERATING          = 800,
    LL_EVENT_TTS_PLAYING             = 801,
    LL_EVENT_TTS_COMPLETED           = 802,
    LL_EVENT_TTS_INTERRUPTED         = 803,

    LL_EVENT_VOICE_CREATED           = 900,
    LL_EVENT_VOICE_UPDATED           = 901,
    LL_EVENT_VOICE_DELETED           = 902,

    LL_EVENT_MODEL_LOADING           = 1000,
    LL_EVENT_MODEL_READY             = 1001,
    LL_EVENT_MODEL_UNLOADED          = 1002,
    LL_EVENT_MODEL_ERROR             = 1003,

    LL_EVENT_RESOURCE_MEMORY_WARNING = 1100,
    LL_EVENT_RESOURCE_THERMAL_WARNING= 1101,
    LL_EVENT_RESOURCE_DEGRADED       = 1102,

    LL_EVENT_ENGINE_ERROR            = 1200
} ll_event_type_t;

/* =========================================================================
 * Opaque Handles & Owned Buffers
 * ========================================================================= */
typedef struct ll_engine ll_engine_t;

typedef struct ll_buffer {
    uint8_t * data;
    size_t    size;
} ll_buffer_t;

typedef struct ll_audio_buffer {
    float * samples;
    size_t  n_samples;
    int32_t sample_rate;
    int32_t channels;
} ll_audio_buffer_t;

/* =========================================================================
 * Configuration & Telemetry Structs
 * ========================================================================= */
typedef struct ll_engine_config {
    int32_t             abi_version;
    const char *        data_dir;              /* Local directory for SQLite, voice profiles, cache */
    const char *        models_dir;            /* Local directory for downloaded/imported models */
    int32_t             memory_budget_mb;      /* 0 = auto-detect from device RAM */
    int32_t             max_cpu_threads;       /* 0 = auto-detect physical cores */
    bool                use_gpu;               /* Enable Metal/Vulkan if available */
    bool                native_aec_active;     /* True if OS VoiceProcessingIO / Android AEC is active */
    bool                save_history_default;  /* Default true; raw audio is never saved by default */
    bool                allow_low_ram_swapping;/* True for 4 GB devices to unload heavy models sequentially */
    ll_barge_in_policy_t barge_in_policy;
} ll_engine_config_t;

typedef struct ll_device_capabilities {
    uint64_t total_ram_bytes;
    uint64_t available_ram_bytes;
    int32_t  cpu_logical_cores;
    int32_t  cpu_physical_cores;
    bool     has_metal;
    bool     has_vulkan;
    bool     has_neon;
    bool     has_avx2;
    int32_t  recommended_memory_budget_mb;
    int32_t  ram_tier; /* 4 = low (<=4GB), 6 = standard (6-8GB), 16 = high (>8GB) */
} ll_device_capabilities_t;

typedef struct ll_engine_metrics {
    ll_session_state_t     session_state;
    ll_audio_state_t       audio_state;
    ll_stt_state_t         stt_state;
    ll_translation_state_t translation_state;
    ll_llm_state_t         llm_state;
    ll_tts_state_t         tts_state;
    uint64_t               rss_bytes;
    uint64_t               peak_rss_bytes;
    uint64_t               audio_frames_pushed;
    uint64_t               audio_overruns;
    double                 last_stt_first_partial_ms;
    double                 last_translation_ms;
    double                 last_llm_ttft_ms;
    double                 last_tts_first_audio_ms;
    int32_t                thermal_state; /* 0=nominal, 1=fair, 2=serious, 3=critical */
} ll_engine_metrics_t;

typedef struct ll_event {
    ll_event_type_t type;
    uint64_t        sequence;
    int64_t         timestamp_ms;
    const char *    session_id;
    const char *    utterance_id;
    const char *    payload_json; /* UTF-8 JSON payload; valid during callback only */
} ll_event_t;

typedef void (*ll_event_callback_t)(const ll_event_t * event, void * user_data);

/* Streaming PCM playback callback invoked from native worker thread (never audio RT thread) */
typedef bool (*ll_tts_pcm_callback_t)(const float * samples, size_t n_samples, int32_t sample_rate, void * user_data);

/* =========================================================================
 * Lifecycle & Inspection
 * ========================================================================= */
LL_API void        ll_engine_default_config(ll_engine_config_t * config);
LL_API ll_engine_t * ll_engine_create(const ll_engine_config_t * config, ll_status_t * out_status);
LL_API void        ll_engine_destroy(ll_engine_t * engine);

LL_API ll_status_t ll_get_device_capabilities(ll_device_capabilities_t * out_caps);
LL_API ll_status_t ll_get_engine_metrics(ll_engine_t * engine, ll_engine_metrics_t * out_metrics);
LL_API const char * ll_error_message(ll_status_t status);
LL_API const char * ll_engine_last_error(ll_engine_t * engine);
LL_API void        ll_buffer_release(ll_buffer_t * buffer);
LL_API void        ll_audio_buffer_release(ll_audio_buffer_t * buffer);

/* =========================================================================
 * Model Manager
 * ========================================================================= */
LL_API ll_status_t ll_model_install(ll_engine_t * engine, const char * model_id, const char * source_path, const char * expected_sha256);
LL_API ll_status_t ll_model_load(ll_engine_t * engine, ll_model_kind_t kind, const char * model_path);
LL_API ll_status_t ll_model_unload(ll_engine_t * engine, ll_model_kind_t kind);
LL_API ll_status_t ll_model_verify(const char * file_path, const char * expected_sha256, bool * out_valid);

/* =========================================================================
 * Session Control & Language / Mode Configuration
 * ========================================================================= */
LL_API ll_status_t ll_session_start(ll_engine_t * engine, const char * session_id_optional, ll_buffer_t * out_session_id);
LL_API ll_status_t ll_session_pause(ll_engine_t * engine);
LL_API ll_status_t ll_session_resume(ll_engine_t * engine);
LL_API ll_status_t ll_session_stop(ll_engine_t * engine);

LL_API ll_status_t ll_set_languages(ll_engine_t * engine, const char * native_lang, const char * partner_lang);
LL_API ll_status_t ll_set_conversation_mode(ll_engine_t * engine, ll_conversation_mode_t mode, const char * context_name);
LL_API ll_status_t ll_set_thermal_state(ll_engine_t * engine, int32_t thermal_state);

/* =========================================================================
 * Realtime Always-on Audio Ingestion (RT-safe, lock-free ring buffer)
 * ========================================================================= */
LL_API ll_status_t ll_audio_push_pcm(ll_engine_t * engine, const float * samples, size_t n_samples, int32_t sample_rate);
LL_API ll_status_t ll_audio_set_playback_reference(ll_engine_t * engine, const float * samples, size_t n_samples, int32_t sample_rate);
LL_API ll_status_t ll_audio_notify_interruption(ll_engine_t * engine, bool began);
LL_API ll_status_t ll_audio_notify_device_changed(ll_engine_t * engine, const char * device_name);

/* =========================================================================
 * Translation & Smart Reply (Local LLM)
 * ========================================================================= */
LL_API ll_status_t ll_translate_text(ll_engine_t * engine,
                                     const char *  text,
                                     const char *  source_lang,
                                     const char *  target_lang,
                                     ll_buffer_t * out_utf8_text);

LL_API ll_status_t ll_generate_reply(ll_engine_t * engine,
                                     const char *  utterance_id,
                                     const char *  partner_text,
                                     const char *  context_hint,
                                     ll_buffer_t * out_json_suggestions);

LL_API ll_status_t ll_cancel_reply(ll_engine_t * engine);

/* =========================================================================
 * Personal Voice Profile & TTS (Zero-shot Cross-lingual Cloning)
 * ========================================================================= */
LL_API ll_status_t ll_voice_profile_create(ll_engine_t * engine,
                                           const char *  profile_name,
                                           const float * ref_pcm_24k,
                                           size_t        n_samples,
                                           const char *  ref_transcript,
                                           const char *  ref_lang,
                                           bool          user_consent_confirmed,
                                           ll_buffer_t * out_profile_id);

LL_API ll_status_t ll_voice_profile_delete(ll_engine_t * engine, const char * profile_id);
LL_API ll_status_t ll_voice_profile_select(ll_engine_t * engine, const char * profile_id_or_null_for_default);
LL_API ll_status_t ll_voice_profile_list_json(ll_engine_t * engine, ll_buffer_t * out_json);

LL_API ll_status_t ll_tts_generate(ll_engine_t *       engine,
                                   const char *        text,
                                   const char *        lang,
                                   const char *        voice_profile_id_or_null,
                                   float               speed,
                                   ll_audio_buffer_t * out_audio);

LL_API ll_status_t ll_tts_play(ll_engine_t *         engine,
                               const char *          text,
                               const char *          lang,
                               const char *          voice_profile_id_or_null,
                               float                 speed,
                               ll_tts_pcm_callback_t pcm_cb,
                               void *                user_data);

LL_API ll_status_t ll_tts_cancel(ll_engine_t * engine);

/* =========================================================================
 * Local Knowledge (SQLite FTS5) & Conversation History
 * ========================================================================= */
LL_API ll_status_t ll_knowledge_upsert(ll_engine_t * engine,
                                       const char *  doc_id,
                                       const char *  category,
                                       const char *  title,
                                       const char *  content);
LL_API ll_status_t ll_knowledge_search_json(ll_engine_t * engine,
                                            const char *  query,
                                            int32_t       limit,
                                            ll_buffer_t * out_json);
LL_API ll_status_t ll_knowledge_delete(ll_engine_t * engine, const char * doc_id);

LL_API ll_status_t ll_history_list_json(ll_engine_t * engine, int32_t limit, ll_buffer_t * out_json);
LL_API ll_status_t ll_history_export(ll_engine_t * engine,
                                     const char *  session_id,
                                     const char *  format, /* "txt", "json", "srt" */
                                     ll_buffer_t * out_content);
LL_API ll_status_t ll_history_delete_session(ll_engine_t * engine, const char * session_id);
LL_API ll_status_t ll_history_clear_all(ll_engine_t * engine);

/* =========================================================================
 * Event Subscription
 * ========================================================================= */
LL_API uint64_t    ll_event_subscribe(ll_engine_t * engine, ll_event_callback_t cb, void * user_data);
LL_API ll_status_t ll_event_unsubscribe(ll_engine_t * engine, uint64_t subscription_id);
/* Thread-safe polling drain for FFI runtimes (e.g. Dart FFI): returns JSON array of queued events */
LL_API ll_status_t ll_event_poll_json(ll_engine_t * engine, ll_buffer_t * out_json_array);

#ifdef __cplusplus
}
#endif

#endif /* LINGUALIVE_C_API_H */
