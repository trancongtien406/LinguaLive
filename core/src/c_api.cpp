#include "lingualive.h"
#include "lingualive/engine.hpp"

#include <cstdlib>
#include <cstring>
#include <exception>
#include <sstream>

struct ll_engine {
    lingualive::Engine impl;
    explicit ll_engine(const ll_engine_config_t& cfg) : impl(cfg) {}
};

namespace {

ll_status_t copy_string_to_buffer(const std::string& str, ll_buffer_t* out) {
    if (!out) return LL_OK;
    out->data = nullptr;
    out->size = 0;
    auto* mem = static_cast<uint8_t*>(std::malloc(str.size() + 1));
    if (!mem) return LL_ERR_OUT_OF_MEMORY;
    if (!str.empty()) std::memcpy(mem, str.data(), str.size());
    mem[str.size()] = '\0';
    out->data = mem;
    out->size = str.size();
    return LL_OK;
}

} // namespace

extern "C" {

void ll_engine_default_config(ll_engine_config_t* config) {
    if (!config) return;
    std::memset(config, 0, sizeof(*config));
    config->abi_version = LL_ABI_VERSION;
    config->data_dir = "./lingualive_data";
    config->models_dir = "./models";
    config->memory_budget_mb = 0;
    config->max_cpu_threads = 0;
    config->use_gpu = true;
    config->native_aec_active = false;
    config->save_history_default = true;
    config->allow_low_ram_swapping = true;
    config->barge_in_policy = LL_BARGE_IN_CANCEL;
}

ll_engine_t* ll_engine_create(const ll_engine_config_t* config, ll_status_t* out_status) {
    try {
        ll_engine_config_t cfg{};
        if (config) {
            if (config->abi_version != LL_ABI_VERSION) {
                if (out_status) *out_status = LL_ERR_ABI_MISMATCH;
                return nullptr;
            }
            cfg = *config;
        } else {
            ll_engine_default_config(&cfg);
        }

        auto* eng = new ll_engine(cfg);
        std::string err;
        if (!eng->impl.init(&err)) {
            delete eng;
            if (out_status) *out_status = LL_ERR_INTERNAL;
            return nullptr;
        }
        if (out_status) *out_status = LL_OK;
        return eng;
    } catch (...) {
        if (out_status) *out_status = LL_ERR_INTERNAL;
        return nullptr;
    }
}

void ll_engine_destroy(ll_engine_t* engine) {
    try {
        delete engine;
    } catch (...) {
    }
}

ll_status_t ll_get_device_capabilities(ll_device_capabilities_t* out_caps) {
    if (!out_caps) return LL_ERR_INVALID_ARG;
    try {
        *out_caps = lingualive::DeviceInfo::query_capabilities();
        return LL_OK;
    } catch (...) {
        return LL_ERR_INTERNAL;
    }
}

ll_status_t ll_get_engine_metrics(ll_engine_t* engine, ll_engine_metrics_t* out_metrics) {
    if (!engine || !out_metrics) return LL_ERR_INVALID_ARG;
    try {
        *out_metrics = engine->impl.metrics();
        return LL_OK;
    } catch (...) {
        return LL_ERR_INTERNAL;
    }
}

const char* ll_error_message(ll_status_t status) {
    switch (status) {
        case LL_OK: return "OK";
        case LL_ERR_INVALID_ARG: return "Invalid argument";
        case LL_ERR_ABI_MISMATCH: return "C ABI version mismatch";
        case LL_ERR_NOT_INITIALIZED: return "Engine not initialized";
        case LL_ERR_INVALID_STATE: return "Invalid session state transition";
        case LL_ERR_MODEL_NOT_FOUND: return "Model file not found";
        case LL_ERR_MODEL_VERIFY_FAILED: return "Model SHA-256 verification failed";
        case LL_ERR_MODEL_LOAD_FAILED: return "Failed to load model into runtime";
        case LL_ERR_OUT_OF_MEMORY: return "Out of memory";
        case LL_ERR_RUNTIME_UNAVAILABLE: return "Native runtime unavailable";
        case LL_ERR_INFERENCE_FAILED: return "Inference failed";
        case LL_ERR_CANCELLED: return "Operation cancelled";
        case LL_ERR_STORAGE_FAILED: return "Local storage error";
        case LL_ERR_AUDIO_OVERRUN: return "Audio ring buffer overrun";
        case LL_ERR_PERMISSION_DENIED: return "Permission or user consent required";
        default: return "Internal engine error";
    }
}

const char* ll_engine_last_error(ll_engine_t* engine) {
    if (!engine) return "";
    static thread_local std::string tls_err;
    try {
        tls_err = engine->impl.last_error();
        return tls_err.c_str();
    } catch (...) {
        return "Internal error";
    }
}

void ll_buffer_release(ll_buffer_t* buffer) {
    if (!buffer) return;
    if (buffer->data) {
        std::free(buffer->data);
        buffer->data = nullptr;
    }
    buffer->size = 0;
}

void ll_audio_buffer_release(ll_audio_buffer_t* buffer) {
    if (!buffer) return;
    if (buffer->samples) {
        std::free(buffer->samples);
        buffer->samples = nullptr;
    }
    buffer->n_samples = 0;
    buffer->sample_rate = 0;
    buffer->channels = 0;
}

ll_status_t ll_model_install(ll_engine_t* engine, const char* model_id, const char* source_path, const char* expected_sha256) {
    if (!engine || !model_id || !source_path) return LL_ERR_INVALID_ARG;
    try {
        return engine->impl.install_model(model_id, source_path, expected_sha256 ? expected_sha256 : "");
    } catch (...) {
        return LL_ERR_INTERNAL;
    }
}

ll_status_t ll_model_load(ll_engine_t* engine, ll_model_kind_t kind, const char* model_path) {
    if (!engine || !model_path) return LL_ERR_INVALID_ARG;
    try {
        return engine->impl.load_model(kind, model_path);
    } catch (...) {
        return LL_ERR_INTERNAL;
    }
}

ll_status_t ll_model_unload(ll_engine_t* engine, ll_model_kind_t kind) {
    if (!engine) return LL_ERR_INVALID_ARG;
    try {
        return engine->impl.unload_model(kind);
    } catch (...) {
        return LL_ERR_INTERNAL;
    }
}

ll_status_t ll_model_verify(const char* file_path, const char* expected_sha256, bool* out_valid) {
    if (!file_path || !expected_sha256 || !out_valid) return LL_ERR_INVALID_ARG;
    try {
        std::string actual;
        if (!lingualive::Sha256::hash_file(file_path, actual)) {
            *out_valid = false;
            return LL_ERR_MODEL_NOT_FOUND;
        }
        *out_valid = (actual == expected_sha256);
        return LL_OK;
    } catch (...) {
        *out_valid = false;
        return LL_ERR_INTERNAL;
    }
}

ll_status_t ll_session_start(ll_engine_t* engine, const char* session_id_optional, ll_buffer_t* out_session_id) {
    if (!engine) return LL_ERR_INVALID_ARG;
    try {
        std::string sid;
        const ll_status_t rc = engine->impl.start_session(session_id_optional ? session_id_optional : "", sid);
        if (rc != LL_OK) return rc;
        return copy_string_to_buffer(sid, out_session_id);
    } catch (...) {
        return LL_ERR_INTERNAL;
    }
}

ll_status_t ll_session_pause(ll_engine_t* engine) {
    if (!engine) return LL_ERR_INVALID_ARG;
    try { return engine->impl.pause_session(); } catch (...) { return LL_ERR_INTERNAL; }
}

ll_status_t ll_session_resume(ll_engine_t* engine) {
    if (!engine) return LL_ERR_INVALID_ARG;
    try { return engine->impl.resume_session(); } catch (...) { return LL_ERR_INTERNAL; }
}

ll_status_t ll_session_stop(ll_engine_t* engine) {
    if (!engine) return LL_ERR_INVALID_ARG;
    try { return engine->impl.stop_session(); } catch (...) { return LL_ERR_INTERNAL; }
}

ll_status_t ll_set_languages(ll_engine_t* engine, const char* native_lang, const char* partner_lang) {
    if (!engine || !native_lang || !partner_lang) return LL_ERR_INVALID_ARG;
    try { return engine->impl.set_languages(native_lang, partner_lang); } catch (...) { return LL_ERR_INTERNAL; }
}

ll_status_t ll_set_conversation_mode(ll_engine_t* engine, ll_conversation_mode_t mode, const char* context_name) {
    if (!engine) return LL_ERR_INVALID_ARG;
    try { return engine->impl.set_conversation_mode(mode, context_name ? context_name : ""); } catch (...) { return LL_ERR_INTERNAL; }
}

ll_status_t ll_set_thermal_state(ll_engine_t* engine, int32_t thermal_state) {
    if (!engine) return LL_ERR_INVALID_ARG;
    try { engine->impl.set_thermal_state(thermal_state); return LL_OK; } catch (...) { return LL_ERR_INTERNAL; }
}

ll_status_t ll_audio_push_pcm(ll_engine_t* engine, const float* samples, size_t n_samples, int32_t sample_rate) {
    if (!engine) return LL_ERR_INVALID_ARG;
    return engine->impl.push_pcm(samples, n_samples, sample_rate);
}

ll_status_t ll_audio_set_playback_reference(ll_engine_t* engine, const float* samples, size_t n_samples, int32_t sample_rate) {
    if (!engine) return LL_ERR_INVALID_ARG;
    return engine->impl.set_playback_reference(samples, n_samples, sample_rate);
}

ll_status_t ll_audio_notify_interruption(ll_engine_t* engine, bool began) {
    if (!engine) return LL_ERR_INVALID_ARG;
    try { engine->impl.notify_audio_interruption(began); return LL_OK; } catch (...) { return LL_ERR_INTERNAL; }
}

ll_status_t ll_audio_notify_device_changed(ll_engine_t* engine, const char* device_name) {
    if (!engine) return LL_ERR_INVALID_ARG;
    try { engine->impl.notify_audio_device_changed(device_name ? device_name : ""); return LL_OK; } catch (...) { return LL_ERR_INTERNAL; }
}

ll_status_t ll_translate_text(ll_engine_t* engine, const char* text, const char* source_lang, const char* target_lang, ll_buffer_t* out_utf8_text) {
    if (!engine || !text || !source_lang || !target_lang || !out_utf8_text) return LL_ERR_INVALID_ARG;
    try {
        std::string out;
        const ll_status_t rc = engine->impl.translate_text(text, source_lang, target_lang, out);
        if (rc != LL_OK) return rc;
        return copy_string_to_buffer(out, out_utf8_text);
    } catch (...) {
        return LL_ERR_INTERNAL;
    }
}

ll_status_t ll_generate_reply(ll_engine_t* engine, const char* utterance_id, const char* partner_text, const char* context_hint, ll_buffer_t* out_json_suggestions) {
    if (!engine || !partner_text || !out_json_suggestions) return LL_ERR_INVALID_ARG;
    try {
        std::string out;
        const ll_status_t rc = engine->impl.generate_reply(utterance_id ? utterance_id : "utt-manual",
                                                           partner_text,
                                                           context_hint ? context_hint : "",
                                                           out);
        if (rc != LL_OK) return rc;
        return copy_string_to_buffer(out, out_json_suggestions);
    } catch (...) {
        return LL_ERR_INTERNAL;
    }
}

ll_status_t ll_cancel_reply(ll_engine_t* engine) {
    if (!engine) return LL_ERR_INVALID_ARG;
    try { engine->impl.cancel_reply(); return LL_OK; } catch (...) { return LL_ERR_INTERNAL; }
}

ll_status_t ll_voice_profile_create(ll_engine_t* engine,
                                    const char* profile_name,
                                    const float* ref_pcm_24k,
                                    size_t n_samples,
                                    const char* ref_transcript,
                                    const char* ref_lang,
                                    bool user_consent_confirmed,
                                    ll_buffer_t* out_profile_id) {
    if (!engine || !profile_name || !ref_pcm_24k) return LL_ERR_INVALID_ARG;
    try {
        std::string pid;
        const ll_status_t rc = engine->impl.create_voice_profile(
            profile_name, ref_pcm_24k, n_samples,
            ref_transcript ? ref_transcript : "",
            ref_lang ? ref_lang : "vi",
            user_consent_confirmed, pid);
        if (rc != LL_OK) return rc;
        return copy_string_to_buffer(pid, out_profile_id);
    } catch (...) {
        return LL_ERR_INTERNAL;
    }
}

ll_status_t ll_voice_profile_delete(ll_engine_t* engine, const char* profile_id) {
    if (!engine || !profile_id) return LL_ERR_INVALID_ARG;
    try { return engine->impl.delete_voice_profile(profile_id); } catch (...) { return LL_ERR_INTERNAL; }
}

ll_status_t ll_voice_profile_select(ll_engine_t* engine, const char* profile_id_or_null_for_default) {
    if (!engine) return LL_ERR_INVALID_ARG;
    try { return engine->impl.select_voice_profile(profile_id_or_null_for_default ? profile_id_or_null_for_default : ""); } catch (...) { return LL_ERR_INTERNAL; }
}

ll_status_t ll_voice_profile_list_json(ll_engine_t* engine, ll_buffer_t* out_json) {
    if (!engine || !out_json) return LL_ERR_INVALID_ARG;
    try { return copy_string_to_buffer(engine->impl.list_voice_profiles_json(), out_json); } catch (...) { return LL_ERR_INTERNAL; }
}

ll_status_t ll_tts_generate(ll_engine_t* engine,
                            const char* text,
                            const char* lang,
                            const char* voice_profile_id_or_null,
                            float speed,
                            ll_audio_buffer_t* out_audio) {
    if (!engine || !text || !out_audio) return LL_ERR_INVALID_ARG;
    std::memset(out_audio, 0, sizeof(*out_audio));
    try {
        lingualive::TtsEngine::SynthResult res{};
        const ll_status_t rc = engine->impl.tts_generate(
            text, lang ? lang : "", voice_profile_id_or_null ? voice_profile_id_or_null : "", speed, res);
        if (rc != LL_OK) return rc;
        if (!res.pcm_24k.empty()) {
            auto* mem = static_cast<float*>(std::malloc(res.pcm_24k.size() * sizeof(float)));
            if (!mem) return LL_ERR_OUT_OF_MEMORY;
            std::memcpy(mem, res.pcm_24k.data(), res.pcm_24k.size() * sizeof(float));
            out_audio->samples = mem;
            out_audio->n_samples = res.pcm_24k.size();
            out_audio->sample_rate = res.sample_rate;
            out_audio->channels = 1;
        }
        return LL_OK;
    } catch (...) {
        return LL_ERR_INTERNAL;
    }
}

ll_status_t ll_tts_play(ll_engine_t* engine,
                        const char* text,
                        const char* lang,
                        const char* voice_profile_id_or_null,
                        float speed,
                        ll_tts_pcm_callback_t pcm_cb,
                        void* user_data) {
    if (!engine || !text) return LL_ERR_INVALID_ARG;
    try {
        return engine->impl.tts_play(text, lang ? lang : "", voice_profile_id_or_null ? voice_profile_id_or_null : "", speed, pcm_cb, user_data);
    } catch (...) {
        return LL_ERR_INTERNAL;
    }
}

ll_status_t ll_tts_cancel(ll_engine_t* engine) {
    if (!engine) return LL_ERR_INVALID_ARG;
    try { engine->impl.tts_cancel(); return LL_OK; } catch (...) { return LL_ERR_INTERNAL; }
}

ll_status_t ll_knowledge_upsert(ll_engine_t* engine, const char* doc_id, const char* category, const char* title, const char* content) {
    if (!engine || !doc_id || !title || !content) return LL_ERR_INVALID_ARG;
    try {
        lingualive::KnowledgeDoc doc{doc_id, category ? category : "note", title, content};
        std::string err;
        if (!engine->impl.store().upsert_knowledge(doc, &err)) {
            engine->impl.set_last_error(err);
            return LL_ERR_STORAGE_FAILED;
        }
        return LL_OK;
    } catch (...) {
        return LL_ERR_INTERNAL;
    }
}

ll_status_t ll_knowledge_search_json(ll_engine_t* engine, const char* query, int32_t limit, ll_buffer_t* out_json) {
    if (!engine || !query || !out_json) return LL_ERR_INVALID_ARG;
    try {
        auto docs = engine->impl.store().search_knowledge(query, limit);
        std::ostringstream os;
        os << "[";
        for (size_t i = 0; i < docs.size(); ++i) {
            if (i > 0) os << ",";
            os << "{\"id\":\"" << lingualive::EventBus::escape_json(docs[i].id) << "\","
               << "\"category\":\"" << lingualive::EventBus::escape_json(docs[i].category) << "\","
               << "\"title\":\"" << lingualive::EventBus::escape_json(docs[i].title) << "\","
               << "\"content\":\"" << lingualive::EventBus::escape_json(docs[i].content) << "\"}";
        }
        os << "]";
        return copy_string_to_buffer(os.str(), out_json);
    } catch (...) {
        return LL_ERR_INTERNAL;
    }
}

ll_status_t ll_knowledge_delete(ll_engine_t* engine, const char* doc_id) {
    if (!engine || !doc_id) return LL_ERR_INVALID_ARG;
    try { return engine->impl.store().delete_knowledge(doc_id) ? LL_OK : LL_ERR_STORAGE_FAILED; } catch (...) { return LL_ERR_INTERNAL; }
}

ll_status_t ll_history_list_json(ll_engine_t* engine, int32_t limit, ll_buffer_t* out_json) {
    if (!engine || !out_json) return LL_ERR_INVALID_ARG;
    try { return copy_string_to_buffer(engine->impl.store().list_sessions_json(limit), out_json); } catch (...) { return LL_ERR_INTERNAL; }
}

ll_status_t ll_history_export(ll_engine_t* engine, const char* session_id, const char* format, ll_buffer_t* out_content) {
    if (!engine || !session_id || !format || !out_content) return LL_ERR_INVALID_ARG;
    try { return copy_string_to_buffer(engine->impl.store().export_session(session_id, format), out_content); } catch (...) { return LL_ERR_INTERNAL; }
}

ll_status_t ll_history_delete_session(ll_engine_t* engine, const char* session_id) {
    if (!engine || !session_id) return LL_ERR_INVALID_ARG;
    try { return engine->impl.store().delete_session(session_id) ? LL_OK : LL_ERR_STORAGE_FAILED; } catch (...) { return LL_ERR_INTERNAL; }
}

ll_status_t ll_history_clear_all(ll_engine_t* engine) {
    if (!engine) return LL_ERR_INVALID_ARG;
    try { return engine->impl.store().clear_all_history() ? LL_OK : LL_ERR_STORAGE_FAILED; } catch (...) { return LL_ERR_INTERNAL; }
}

uint64_t ll_event_subscribe(ll_engine_t* engine, ll_event_callback_t cb, void* user_data) {
    if (!engine || !cb) return 0;
    try { return engine->impl.events().subscribe(cb, user_data); } catch (...) { return 0; }
}

ll_status_t ll_event_unsubscribe(ll_engine_t* engine, uint64_t subscription_id) {
    if (!engine || subscription_id == 0) return LL_ERR_INVALID_ARG;
    try { return engine->impl.events().unsubscribe(subscription_id) ? LL_OK : LL_ERR_INVALID_ARG; } catch (...) { return LL_ERR_INTERNAL; }
}

ll_status_t ll_event_poll_json(ll_engine_t* engine, ll_buffer_t* out_json_array) {
    if (!engine || !out_json_array) return LL_ERR_INVALID_ARG;
    try { return copy_string_to_buffer(engine->impl.events().drain_queued_json(), out_json_array); } catch (...) { return LL_ERR_INTERNAL; }
}

} // extern "C"
