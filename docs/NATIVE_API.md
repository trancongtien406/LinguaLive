# LinguaLive — Native C ABI Reference

Header: [`bindings/c-api/lingualive.h`](../bindings/c-api/lingualive.h)  
ABI Version: `LL_ABI_VERSION = 1`

## Ownership & Threading Rules
1. **Opaque Handle**: `ll_engine_t*` is created with `ll_engine_create` and released with `ll_engine_destroy`.
2. **Explicit Buffer Ownership**: Every `ll_buffer_t` populated by the core MUST be freed with `ll_buffer_release`. Every `ll_audio_buffer_t` MUST be freed with `ll_audio_buffer_release`.
3. **No C++ Exceptions Across FFI**: Every exported function catches all C++ exceptions and maps them to `ll_status_t` + `ll_engine_last_error`.
4. **RT-Safe Audio Ingestion**: `ll_audio_push_pcm` and `ll_audio_set_playback_reference` push directly into lock-free SPSC ring buffers (`noexcept`, zero heap allocations).
5. **Event Callbacks**: Registered via `ll_event_subscribe` and invoked from native worker threads; UI layers must dispatch to MainActor (Swift) or Isolate/Bloc (Flutter).

## Exported Function Groups
- **Lifecycle**: `ll_engine_default_config`, `ll_engine_create`, `ll_engine_destroy`, `ll_get_device_capabilities`, `ll_get_engine_metrics`, `ll_error_message`, `ll_engine_last_error`, `ll_buffer_release`, `ll_audio_buffer_release`
- **Model Manager**: `ll_model_install`, `ll_model_load`, `ll_model_unload`, `ll_model_verify`
- **Session Control**: `ll_session_start`, `ll_session_pause`, `ll_session_resume`, `ll_session_stop`, `ll_set_languages`, `ll_set_conversation_mode`, `ll_set_thermal_state`
- **Audio**: `ll_audio_push_pcm`, `ll_audio_set_playback_reference`, `ll_audio_notify_interruption`, `ll_audio_notify_device_changed`
- **AI Pipelines**: `ll_translate_text`, `ll_generate_reply`, `ll_cancel_reply`
- **Voice & TTS**: `ll_voice_profile_create`, `ll_voice_profile_delete`, `ll_voice_profile_select`, `ll_voice_profile_list_json`, `ll_tts_generate`, `ll_tts_play`, `ll_tts_cancel`
- **Knowledge & History**: `ll_knowledge_upsert`, `ll_knowledge_search_json`, `ll_knowledge_delete`, `ll_history_list_json`, `ll_history_export`, `ll_history_delete_session`, `ll_history_clear_all`
- **Events**: `ll_event_subscribe`, `ll_event_unsubscribe`
