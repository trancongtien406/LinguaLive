#pragma once

#include "lingualive.h"

#include <atomic>

namespace lingualive {

/**
 * Independent Session & Per-Pipeline State Machine (Section 20).
 * Audio listening, STT, Translation, LLM, and TTS each track their own state
 * independently so listening NEVER stops while translating, replying, or speaking.
 */
class EngineStateMachine {
public:
    ll_session_state_t session() const noexcept { return session_.load(std::memory_order_acquire); }
    ll_audio_state_t audio() const noexcept { return audio_.load(std::memory_order_acquire); }
    ll_stt_state_t stt() const noexcept { return stt_.load(std::memory_order_acquire); }
    ll_translation_state_t translation() const noexcept { return translation_.load(std::memory_order_acquire); }
    ll_llm_state_t llm() const noexcept { return llm_.load(std::memory_order_acquire); }
    ll_tts_state_t tts() const noexcept { return tts_.load(std::memory_order_acquire); }

    void set_session(ll_session_state_t s) noexcept { session_.store(s, std::memory_order_release); }
    void set_audio(ll_audio_state_t s) noexcept { audio_.store(s, std::memory_order_release); }
    void set_stt(ll_stt_state_t s) noexcept { stt_.store(s, std::memory_order_release); }
    void set_translation(ll_translation_state_t s) noexcept { translation_.store(s, std::memory_order_release); }
    void set_llm(ll_llm_state_t s) noexcept { llm_.store(s, std::memory_order_release); }
    void set_tts(ll_tts_state_t s) noexcept { tts_.store(s, std::memory_order_release); }

    bool is_listening() const noexcept {
        return session() == LL_SESSION_ACTIVE && audio() == LL_AUDIO_LISTENING;
    }

private:
    std::atomic<ll_session_state_t> session_{LL_SESSION_UNINITIALIZED};
    std::atomic<ll_audio_state_t> audio_{LL_AUDIO_IDLE};
    std::atomic<ll_stt_state_t> stt_{LL_STT_IDLE};
    std::atomic<ll_translation_state_t> translation_{LL_TRANSLATION_IDLE};
    std::atomic<ll_llm_state_t> llm_{LL_LLM_IDLE};
    std::atomic<ll_tts_state_t> tts_{LL_TTS_IDLE};
};

} // namespace lingualive
