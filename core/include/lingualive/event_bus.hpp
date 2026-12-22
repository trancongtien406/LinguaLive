#pragma once

#include "lingualive.h"

#include <atomic>
#include <chrono>
#include <cstdint>
#include <deque>
#include <mutex>
#include <sstream>
#include <string>
#include <unordered_map>
#include <vector>

namespace lingualive {

class EventBus {
public:
    uint64_t subscribe(ll_event_callback_t cb, void* user_data) {
        if (!cb) return 0;
        std::lock_guard<std::mutex> lock(mu_);
        const uint64_t id = next_sub_id_++;
        subs_[id] = Subscriber{cb, user_data};
        return id;
    }

    bool unsubscribe(uint64_t id) {
        std::lock_guard<std::mutex> lock(mu_);
        return subs_.erase(id) > 0;
    }

    void emit(ll_event_type_t type,
              const std::string& session_id,
              const std::string& utterance_id,
              const std::string& payload_json) {
        const uint64_t seq = seq_.fetch_add(1, std::memory_order_relaxed) + 1;
        const int64_t ts = std::chrono::duration_cast<std::chrono::milliseconds>(
                               std::chrono::system_clock::now().time_since_epoch())
                               .count();

        std::vector<Subscriber> snapshot;
        {
            std::lock_guard<std::mutex> lock(mu_);
            if (poll_queue_.size() >= 256) {
                poll_queue_.pop_front();
            }
            poll_queue_.push_back(QueuedEvent{
                static_cast<int32_t>(type), seq, ts, session_id, utterance_id,
                payload_json.empty() ? "{}" : payload_json
            });

            snapshot.reserve(subs_.size());
            for (const auto& [_, sub] : subs_) {
                snapshot.push_back(sub);
            }
        }
        if (snapshot.empty()) return;

        ll_event_t ev{};
        ev.type = type;
        ev.sequence = seq;
        ev.timestamp_ms = ts;
        ev.session_id = session_id.empty() ? nullptr : session_id.c_str();
        ev.utterance_id = utterance_id.empty() ? nullptr : utterance_id.c_str();
        ev.payload_json = payload_json.empty() ? "{}" : payload_json.c_str();

        for (const auto& sub : snapshot) {
            sub.cb(&ev, sub.user_data);
        }
    }

    std::string drain_queued_json() {
        std::deque<QueuedEvent> drained;
        {
            std::lock_guard<std::mutex> lock(mu_);
            drained.swap(poll_queue_);
        }
        if (drained.empty()) return "[]";
        std::ostringstream os;
        os << "[";
        for (size_t i = 0; i < drained.size(); ++i) {
            if (i > 0) os << ",";
            const auto& e = drained[i];
            os << "{\"type\":" << e.type
               << ",\"sequence\":" << e.sequence
               << ",\"timestampMs\":" << e.timestamp_ms
               << ",\"sessionId\":\"" << escape_json(e.session_id) << "\""
               << ",\"utteranceId\":\"" << escape_json(e.utterance_id) << "\""
               << ",\"payload\":" << e.payload_json << "}";
        }
        os << "]";
        return os.str();
    }

    static std::string escape_json(const std::string& s) {
        std::string out;
        out.reserve(s.size() + 8);
        for (unsigned char c : s) {
            switch (c) {
                case '\"': out += "\\\""; break;
                case '\\': out += "\\\\"; break;
                case '\b': out += "\\b"; break;
                case '\f': out += "\\f"; break;
                case '\n': out += "\\n"; break;
                case '\r': out += "\\r"; break;
                case '\t': out += "\\t"; break;
                default:
                    if (c < 0x20) {
                        char buf[8];
                        std::snprintf(buf, sizeof(buf), "\\u%04x", c);
                        out += buf;
                    } else {
                        out.push_back(static_cast<char>(c));
                    }
            }
        }
        return out;
    }

private:
    struct Subscriber {
        ll_event_callback_t cb;
        void* user_data;
    };

    struct QueuedEvent {
        int32_t type;
        uint64_t sequence;
        int64_t timestamp_ms;
        std::string session_id;
        std::string utterance_id;
        std::string payload_json;
    };

    std::mutex mu_;
    uint64_t next_sub_id_ = 1;
    std::unordered_map<uint64_t, Subscriber> subs_;
    std::deque<QueuedEvent> poll_queue_;
    std::atomic<uint64_t> seq_{0};
};

} // namespace lingualive
