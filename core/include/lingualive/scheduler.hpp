#pragma once

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <functional>
#include <mutex>
#include <queue>
#include <thread>
#include <vector>

namespace lingualive {

enum class TaskPriority : int {
    CRITICAL = 100, // Audio Capture / AEC / VAD
    HIGHEST  = 90,  // STT
    HIGH     = 70,  // Translation / User-requested TTS
    NORMAL   = 50,  // Smart Reply (LLM)
    LOW      = 30,  // TTS Pre-generation
    IDLE     = 10   // Conversation Summary
};

enum class TaskGroup : int {
    AUDIO = 0,
    STT,
    TRANSLATION,
    LLM,
    TTS,
    MAINTENANCE
};

/**
 * Shared Local Inference Scheduler (Section 14).
 * Priority native thread pool with job cancellation per group, thermal throttling,
 * and strict guarantee that LLM/TTS never starve STT or Audio capture.
 */
class InferenceScheduler {
public:
    explicit InferenceScheduler(int32_t max_threads = 0, int32_t memory_budget_mb = 2048);
    ~InferenceScheduler();

    InferenceScheduler(const InferenceScheduler&) = delete;
    InferenceScheduler& operator=(const InferenceScheduler&) = delete;

    // Submit a task; returns a monotonic task ID
    uint64_t submit(TaskPriority priority,
                    TaskGroup group,
                    std::function<void(const std::atomic<bool>& cancelled)> fn);

    // Cancel all queued and in-flight tasks in a given group (e.g. stale LLM reply or interrupted TTS)
    void cancel_group(TaskGroup group);

    // Cancel all tasks across all groups
    void cancel_all();

    void set_thermal_state(int32_t state) noexcept { thermal_state_.store(state, std::memory_order_release); }
    int32_t thermal_state() const noexcept { return thermal_state_.load(std::memory_order_acquire); }

    int32_t recommended_inference_threads(TaskGroup group) const noexcept;
    int32_t memory_budget_mb() const noexcept { return memory_budget_mb_; }

private:
    struct ScheduledTask {
        TaskPriority priority;
        TaskGroup group;
        uint64_t seq;
        uint64_t generation;
        std::function<void(const std::atomic<bool>&)> fn;

        bool operator<(const ScheduledTask& other) const {
            if (priority != other.priority) {
                return static_cast<int>(priority) < static_cast<int>(other.priority);
            }
            return seq > other.seq; // FIFO within same priority
        }
    };

    void worker_loop();

    int32_t max_threads_;
    int32_t memory_budget_mb_;
    std::atomic<int32_t> thermal_state_{0};
    std::atomic<bool> stop_{false};
    std::atomic<uint64_t> next_seq_{1};

    static constexpr size_t kNumGroups = 6;
    std::atomic<uint64_t> group_gen_[kNumGroups];
    std::atomic<bool> group_cancel_flag_[kNumGroups];

    std::mutex mu_;
    std::condition_variable cv_;
    std::priority_queue<ScheduledTask> queue_;
    std::vector<std::thread> workers_;
};

} // namespace lingualive
