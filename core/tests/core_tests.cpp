#include "lingualive.h"
#include "lingualive/dsp_pipeline.hpp"
#include "lingualive/resampler.hpp"
#include "lingualive/ring_buffer.hpp"
#include "lingualive/scheduler.hpp"
#include "lingualive/sha256.hpp"
#include "lingualive/smart_reply_engine.hpp"
#include "lingualive/sqlite_store.hpp"

#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <iostream>
#include <string>
#include <vector>

namespace fs = std::filesystem;

static int g_failures = 0;

#define EXPECT_TRUE(cond)                                                                         \
    do {                                                                                          \
        if (!(cond)) {                                                                            \
            std::cerr << "[FAIL] " << __FILE__ << ":" << __LINE__ << " (" #cond ")\n";            \
            ++g_failures;                                                                         \
        }                                                                                         \
    } while (0)

#define EXPECT_EQ(a, b)                                                                           \
    do {                                                                                          \
        if ((a) != (b)) {                                                                         \
            std::cerr << "[FAIL] " << __FILE__ << ":" << __LINE__ << " (" #a " != " #b ")\n";     \
            ++g_failures;                                                                         \
        }                                                                                         \
    } while (0)

void test_ring_buffer() {
    lingualive::AudioRingBuffer rb(1024);
    std::vector<float> in(512, 0.25f);
    std::vector<float> out(512, 0.0f);

    EXPECT_EQ(rb.push(in.data(), in.size()), 512u);
    EXPECT_EQ(rb.available_read(), 512u);
    EXPECT_EQ(rb.pop(out.data(), out.size()), 512u);
    EXPECT_EQ(rb.available_read(), 0u);
    EXPECT_TRUE(std::fabs(out[100] - 0.25f) < 1e-6f);

    // Overrun tracking
    std::vector<float> big(2048, 0.5f);
    const size_t pushed = rb.push(big.data(), big.size());
    EXPECT_EQ(pushed, 1024u);
    EXPECT_EQ(rb.overruns(), 1u);
    EXPECT_EQ(rb.dropped_samples(), 1024u);
}

void test_resampler() {
    // 48 kHz -> 16 kHz (3:1)
    std::vector<float> in(4800);
    for (size_t i = 0; i < in.size(); ++i) {
        in[i] = std::sin(2.0f * 3.1415926f * 440.0f * static_cast<float>(i) / 48000.0f);
    }
    auto out = lingualive::AudioResampler::resample(in.data(), in.size(), 48000, 16000);
    EXPECT_EQ(out.size(), 1600u);
}

void test_aec_and_dsp() {
    lingualive::AudioDspPipeline::Config cfg{};
    cfg.native_aec_active = false;
    cfg.enable_aec = true;
    cfg.enable_ns = false;
    cfg.enable_agc = false;
    lingualive::AudioDspPipeline dsp(cfg);

    // Generate synthetic playback reference and delayed attenuated echo on mic
    const size_t N = 4096;
    std::vector<float> ref(N), mic(N);
    for (size_t i = 0; i < N; ++i) {
        ref[i] = 0.4f * std::sin(0.07f * static_cast<float>(i)) + 0.2f * std::cos(0.19f * static_cast<float>(i));
    }
    for (size_t i = 0; i < N; ++i) {
        mic[i] = (i >= 16) ? (0.6f * ref[i - 16]) : 0.0f;
    }

    double pre_energy = 0.0;
    for (size_t i = N / 2; i < N; ++i) pre_energy += mic[i] * mic[i];

    dsp.feed_playback_reference(ref.data(), ref.size());
    for (size_t off = 0; off < N; off += 512) {
        dsp.process_capture(mic.data() + off, 512);
    }

    double post_energy = 0.0;
    for (size_t i = N / 2; i < N; ++i) post_energy += mic[i] * mic[i];

    // Adaptive NLMS should significantly attenuate steady echo
    EXPECT_TRUE(post_energy < pre_energy * 0.25);
    EXPECT_TRUE(dsp.echo_detected_last_frame());
}

void test_sha256() {
    const std::string empty_hash = lingualive::Sha256::hash_bytes(nullptr, 0);
    EXPECT_EQ(empty_hash, "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");

    const char* abc = "abc";
    const std::string abc_hash = lingualive::Sha256::hash_bytes(reinterpret_cast<const uint8_t*>(abc), 3);
    EXPECT_EQ(abc_hash, "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
}

void test_sqlite_fts5_and_history() {
    const std::string db_path = (fs::temp_directory_path() / "lingualive_test.db").string();
    std::error_code ec;
    fs::remove(db_path, ec);

    lingualive::SqliteStore store;
    std::string err;
    EXPECT_TRUE(store.open(db_path, &err));

    EXPECT_TRUE(store.upsert_knowledge({"doc-1", "pricing", "Gói Enterprise", "Giá gói Enterprise là 500 USD mỗi tháng, hỗ trợ 24/7."}));
    EXPECT_TRUE(store.upsert_knowledge({"doc-2", "glossary", "LinguaLive", "Keep brand name LinguaLive untranslated."}));

    auto hits = store.search_knowledge("Enterprise", 5);
    EXPECT_EQ(hits.size(), 1u);
    EXPECT_EQ(hits[0].id, "doc-1");

    // Conversation & independent voice profile
    EXPECT_TRUE(store.create_session("sess-1", "vi", "en", "copilot", "business"));
    lingualive::UtteranceRecord u{};
    u.id = "utt-1";
    u.session_id = "sess-1";
    u.speaker = "partner";
    u.source_lang = "en";
    u.target_lang = "vi";
    u.original_text = "How much is the Enterprise plan?";
    u.translated_text = "Gói Enterprise có giá bao nhiêu?";
    u.timestamp_ms = 1000;
    EXPECT_TRUE(store.add_utterance(u));

    lingualive::VoiceProfileRecord vp{"vp-1", "My Voice", "vi", "Xin chào", "/tmp/vp-1.llvr", 2000};
    EXPECT_TRUE(store.save_voice_profile(vp));

    const std::string srt = store.export_session("sess-1", "srt");
    EXPECT_TRUE(srt.find("00:00:00,000 -->") != std::string::npos);
    EXPECT_TRUE(srt.find("Enterprise") != std::string::npos);

    // Clearing all history MUST NOT delete voice profiles
    EXPECT_TRUE(store.clear_all_history());
    auto profiles = store.list_voice_profiles();
    EXPECT_EQ(profiles.size(), 1u);
    EXPECT_EQ(profiles[0].id, "vp-1");

    store.close();
    fs::remove(db_path, ec);
}

void test_event_detector() {
    EXPECT_TRUE(!lingualive::SmartReplyEngine::should_trigger_reply("ok"));
    EXPECT_TRUE(!lingualive::SmartReplyEngine::should_trigger_reply("um"));
    EXPECT_TRUE(lingualive::SmartReplyEngine::should_trigger_reply("Could we schedule a meeting tomorrow at 3 PM?"));
}

void test_c_api_lifecycle() {
    const std::string tmp_dir = (fs::temp_directory_path() / "lingualive_capi_test").string();
    std::error_code ec;
    fs::remove_all(tmp_dir, ec);

    ll_engine_config_t cfg{};
    ll_engine_default_config(&cfg);
    cfg.data_dir = tmp_dir.c_str();
    cfg.models_dir = tmp_dir.c_str();

    ll_status_t st = LL_OK;
    ll_engine_t* eng = ll_engine_create(&cfg, &st);
    EXPECT_EQ(st, LL_OK);
    EXPECT_TRUE(eng != nullptr);

    ll_device_capabilities_t caps{};
    EXPECT_EQ(ll_get_device_capabilities(&caps), LL_OK);
    EXPECT_TRUE(caps.total_ram_bytes > 0);
    EXPECT_TRUE(caps.cpu_logical_cores > 0);

    std::atomic<int> event_count{0};
    const uint64_t sub = ll_event_subscribe(
        eng,
        [](const ll_event_t* ev, void* ud) {
            auto* cnt = static_cast<std::atomic<int>*>(ud);
            if (ev && ev->sequence > 0) cnt->fetch_add(1);
        },
        &event_count);
    EXPECT_TRUE(sub > 0);

    EXPECT_EQ(ll_set_languages(eng, "vi", "en"), LL_OK);
    EXPECT_EQ(ll_set_conversation_mode(eng, LL_MODE_CONVERSATION_COPILOT, "business"), LL_OK);

    ll_buffer_t sid{};
    EXPECT_EQ(ll_session_start(eng, nullptr, &sid), LL_OK);
    EXPECT_TRUE(sid.data != nullptr && sid.size > 0);
    ll_buffer_release(&sid);

    // Push 100ms of silence
    std::vector<float> pcm(1600, 0.0f);
    EXPECT_EQ(ll_audio_push_pcm(eng, pcm.data(), pcm.size(), 16000), LL_OK);

    EXPECT_EQ(ll_session_pause(eng), LL_OK);
    EXPECT_EQ(ll_session_resume(eng), LL_OK);
    EXPECT_EQ(ll_session_stop(eng), LL_OK);
    EXPECT_TRUE(event_count.load() >= 4);

    // Consent enforcement for voice cloning
    std::vector<float> dummy_ref(24000 * 3, 0.1f);
    ll_buffer_t vpid{};
    EXPECT_EQ(ll_voice_profile_create(eng, "Unauthorized", dummy_ref.data(), dummy_ref.size(), "hello", "en", false, &vpid),
              LL_ERR_PERMISSION_DENIED);

    // Path traversal rejection on model_install
    EXPECT_EQ(ll_model_install(eng, "../evil", "/tmp/nonexistent", ""), LL_ERR_INVALID_ARG);

    EXPECT_EQ(ll_event_unsubscribe(eng, sub), LL_OK);
    ll_engine_destroy(eng);
    fs::remove_all(tmp_dir, ec);
}

int main() {
    test_ring_buffer();
    test_resampler();
    test_aec_and_dsp();
    test_sha256();
    test_sqlite_fts5_and_history();
    test_event_detector();
    test_c_api_lifecycle();

    if (g_failures == 0) {
        std::cout << "[PASS] All LinguaLive C++20 Core unit & integration tests passed!\n";
        return 0;
    }
    std::cerr << "[FAIL] " << g_failures << " assertion(s) failed.\n";
    return 1;
}
