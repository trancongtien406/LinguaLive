#include "lingualive.h"

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iostream>
#include <string>
#include <thread>
#include <vector>

static bool load_wav_mono_f32(const std::string& path, std::vector<float>& out, int32_t& out_sr) {
    std::ifstream f(path, std::ios::binary);
    if (!f.is_open()) return false;
    char riff[12];
    f.read(riff, 12);
    if (std::memcmp(riff, "RIFF", 4) != 0 || std::memcmp(riff + 8, "WAVE", 4) != 0) return false;

    uint16_t audio_fmt = 1, channels = 1, bits = 16;
    uint32_t sr = 16000;
    while (f.good()) {
        char id[4];
        uint32_t sz = 0;
        f.read(id, 4);
        f.read(reinterpret_cast<char*>(&sz), 4);
        if (!f.good()) break;
        if (std::memcmp(id, "fmt ", 4) == 0) {
            f.read(reinterpret_cast<char*>(&audio_fmt), 2);
            f.read(reinterpret_cast<char*>(&channels), 2);
            f.read(reinterpret_cast<char*>(&sr), 4);
            f.seekg(6, std::ios::cur);
            f.read(reinterpret_cast<char*>(&bits), 2);
            if (sz > 16) f.seekg(sz - 16, std::ios::cur);
        } else if (std::memcmp(id, "data", 4) == 0) {
            if (bits == 16 && audio_fmt == 1) {
                const size_t n_frames = sz / (2 * channels);
                std::vector<int16_t> raw(n_frames * channels);
                f.read(reinterpret_cast<char*>(raw.data()), sz);
                out.resize(n_frames);
                for (size_t i = 0; i < n_frames; ++i) {
                    float sum = 0.0f;
                    for (uint16_t c = 0; c < channels; ++c) sum += static_cast<float>(raw[i * channels + c]) / 32768.0f;
                    out[i] = sum / static_cast<float>(channels);
                }
                out_sr = static_cast<int32_t>(sr);
                return true;
            }
            return false;
        } else {
            f.seekg(sz, std::ios::cur);
        }
    }
    return false;
}

static bool save_wav_mono_16(const std::string& path, const float* samples, size_t n_samples, int32_t sr) {
    std::ofstream f(path, std::ios::binary);
    if (!f.is_open()) return false;
    const uint32_t data_bytes = static_cast<uint32_t>(n_samples * 2);
    const uint32_t riff_size = 36 + data_bytes;
    const uint16_t audio_fmt = 1, channels = 1, bits = 16, block_align = 2;
    const uint32_t fmt_sz = 16, byte_rate = static_cast<uint32_t>(sr) * 2;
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
    for (size_t i = 0; i < n_samples; ++i) {
        float s = samples[i];
        if (s > 1.0f) s = 1.0f;
        if (s < -1.0f) s = -1.0f;
        int16_t v = static_cast<int16_t>(s * 32767.0f);
        f.write(reinterpret_cast<const char*>(&v), 2);
    }
    return f.good();
}

int main(int argc, char** argv) {
    std::string vad_path, stt_path, llm_path, trans_path, tts_base, tts_codec, wav_in, wav_out;
    for (int i = 1; i + 1 < argc; i += 2) {
        std::string k = argv[i];
        std::string v = argv[i + 1];
        if (k == "--vad") vad_path = v;
        else if (k == "--stt") stt_path = v;
        else if (k == "--llm") llm_path = v;
        else if (k == "--trans") trans_path = v;
        else if (k == "--tts-base") tts_base = v;
        else if (k == "--tts-codec") tts_codec = v;
        else if (k == "--wav") wav_in = v;
        else if (k == "--wav-out") wav_out = v;
    }

    ll_device_capabilities_t caps{};
    ll_get_device_capabilities(&caps);
    std::cout << "=== LinguaLive Native Benchmark ===\n"
              << "Device RAM: " << (caps.total_ram_bytes / (1024ULL * 1024ULL)) << " MB | "
              << "Physical cores: " << caps.cpu_physical_cores << " | "
              << "Metal: " << (caps.has_metal ? "YES" : "NO") << "\n";

    ll_engine_config_t cfg{};
    ll_engine_default_config(&cfg);
    cfg.data_dir = "/tmp/lingualive_bench_data";
    cfg.models_dir = "./models";
    cfg.allow_low_ram_swapping = false;

    ll_status_t st = LL_OK;
    ll_engine_t* eng = ll_engine_create(&cfg, &st);
    if (!eng || st != LL_OK) {
        std::cerr << "Engine create failed: " << ll_error_message(st) << "\n";
        return 1;
    }

    auto timed_load = [&](const char* label, ll_model_kind_t kind, const std::string& p) {
        if (p.empty()) return;
        const auto t0 = std::chrono::steady_clock::now();
        const ll_status_t rc = ll_model_load(eng, kind, p.c_str());
        const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
        std::cout << "[LOAD] " << label << ": " << (rc == LL_OK ? "OK" : ll_engine_last_error(eng))
                  << " (" << ms << " ms)\n";
    };

    timed_load("Silero VAD", LL_MODEL_VAD, vad_path);
    timed_load("Whisper STT", LL_MODEL_STT, stt_path);
    timed_load("Local LLM (Qwen3.5)", LL_MODEL_LLM, llm_path);
    timed_load("Translation", LL_MODEL_TRANSLATION, trans_path);
    timed_load("OmniVoice Base", LL_MODEL_TTS_BASE, tts_base);
    timed_load("OmniVoice Codec", LL_MODEL_TTS_CODEC, tts_codec);

    // Knowledge grounding test
    ll_knowledge_upsert(eng, "k-1", "pricing", "LinguaLive Pro", "LinguaLive Community is 100% free, open-source, and offline.");

    if (!llm_path.empty() || !trans_path.empty()) {
        ll_buffer_t trans_out{};
        const auto t0 = std::chrono::steady_clock::now();
        if (ll_translate_text(eng, "Xin chào, chúng ta có thể họp lúc 3 giờ chiều mai với ngân sách 500 USD không?", "vi", "en", &trans_out) == LL_OK) {
            const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
            std::cout << "[TRANSLATE vi->en] (" << ms << " ms): " << reinterpret_cast<const char*>(trans_out.data) << "\n";
            ll_buffer_release(&trans_out);
        }

        // Test 1: Korean question "밥 먹었어요?" -> Vietnamese + Smart Reply in Korean
        ll_set_languages(eng, "vi", "ko");
        ll_set_conversation_mode(eng, LL_MODE_CONVERSATION_COPILOT, "Hàng ngày - nói chuyện với bạn bè");
        if (ll_translate_text(eng, "밥 먹었어요?", "ko", "vi", &trans_out) == LL_OK) {
            std::cout << "[KO->VI] 밥 먹었어요? => " << reinterpret_cast<const char*>(trans_out.data) << "\n";
            ll_buffer_release(&trans_out);
        }
        if (!llm_path.empty()) {
            ll_buffer_t ko_reply{};
            const auto tr0 = std::chrono::steady_clock::now();
            if (ll_generate_reply(eng, "utt-ko-1", "밥 먹었어요?", "Bạn bè hỏi thăm bữa ăn", &ko_reply) == LL_OK) {
                const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - tr0).count();
                std::cout << "[KO SMART REPLY] (" << ms << " ms): " << reinterpret_cast<const char*>(ko_reply.data) << "\n";
                ll_buffer_release(&ko_reply);
            }
        }

        // Test 2: Custom Say "Phía trước có địch" -> 4 target languages (en, ko, ja, zh)
        const char* targets[4] = {"en", "ko", "ja", "zh"};
        for (const char* tgt : targets) {
            const auto ts0 = std::chrono::steady_clock::now();
            if (ll_translate_text(eng, "Phía trước có địch", "vi", tgt, &trans_out) == LL_OK) {
                const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - ts0).count();
                std::cout << "[CUSTOM SAY vi->" << tgt << "] (" << ms << " ms): "
                          << reinterpret_cast<const char*>(trans_out.data) << "\n";
                ll_buffer_release(&trans_out);
            }
        }
    }

    if (!llm_path.empty()) {
        ll_buffer_t reply_out{};
        const auto t0 = std::chrono::steady_clock::now();
        if (ll_generate_reply(eng, "utt-bench-1", "Hi! Does LinguaLive require any API key or cloud subscription?", "customer_support", &reply_out) == LL_OK) {
            const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
            std::cout << "[SMART REPLY] (" << ms << " ms): " << reinterpret_cast<const char*>(reply_out.data) << "\n";
            ll_buffer_release(&reply_out);
        }
    }

    if (!tts_base.empty() && !tts_codec.empty()) {
        ll_audio_buffer_t audio{};
        const auto t0 = std::chrono::steady_clock::now();
        if (ll_tts_generate(eng, "Hello! LinguaLive runs completely offline on your device.", "en", nullptr, 1.0f, &audio) == LL_OK) {
            const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
            const double dur_s = static_cast<double>(audio.n_samples) / static_cast<double>(audio.sample_rate);
            std::cout << "[TTS] (" << ms << " ms, audio=" << dur_s << " s, RTF=" << (ms / 1000.0 / dur_s) << ")\n";
            if (!wav_out.empty()) {
                save_wav_mono_16(wav_out, audio.samples, audio.n_samples, audio.sample_rate);
                std::cout << "[TTS] Saved WAV to " << wav_out << "\n";
            }
            ll_audio_buffer_release(&audio);
        } else {
            std::cerr << "[TTS FAIL] " << ll_engine_last_error(eng) << "\n";
        }
    }

    if (!stt_path.empty() && !wav_in.empty()) {
        std::vector<float> pcm;
        int32_t sr = 16000;
        if (load_wav_mono_f32(wav_in, pcm, sr)) {
            ll_event_subscribe(
                eng,
                [](const ll_event_t* ev, void*) {
                    if (ev->type == LL_EVENT_STT_FINAL || ev->type == LL_EVENT_TRANSLATION_FINAL) {
                        std::cout << "[EVENT " << ev->type << "] " << ev->payload_json << "\n";
                    }
                },
                nullptr);
            ll_session_start(eng, "bench-session", nullptr);
            // Push audio + 1s trailing silence to trigger VAD endpoint
            ll_audio_push_pcm(eng, pcm.data(), pcm.size(), sr);
            std::vector<float> sil(static_cast<size_t>(sr), 0.0f);
            ll_audio_push_pcm(eng, sil.data(), sil.size(), sr);
            std::this_thread::sleep_for(std::chrono::seconds(4));
            ll_session_stop(eng);
        }
    }

    ll_engine_metrics_t m{};
    ll_get_engine_metrics(eng, &m);
    std::cout << "[METRICS] RSS=" << (m.rss_bytes / (1024ULL * 1024ULL)) << " MB | "
              << "Peak RSS=" << (m.peak_rss_bytes / (1024ULL * 1024ULL)) << " MB\n";

    ll_engine_destroy(eng);
    return 0;
}
