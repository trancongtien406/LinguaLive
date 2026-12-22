#include "lingualive/scheduler.hpp"

#include <algorithm>

namespace lingualive {

InferenceScheduler::InferenceScheduler(int32_t max_threads, int32_t memory_budget_mb)
    : memory_budget_mb_(memory_budget_mb > 0 ? memory_budget_mb : 2048) {
    const int32_t hw = static_cast<int32_t>(std::thread::hardware_concurrency());
    max_threads_ = (max_threads > 0) ? max_threads : std::max(2, hw / 2);

    for (size_t i = 0; i < kNumGroups; ++i) {
        group_gen_[i].store(1, std::memory_order_relaxed);
        group_cancel_flag_[i].store(false, std::memory_order_relaxed);
    }

    // 3 dedicated worker threads: allows STT, Translation/LLM, and TTS to run concurrently
    // while internal thread budgets prevent CPU starvation.
    const size_t num_workers = 3;
    workers_.reserve(num_workers);
    for (size_t i = 0; i < num_workers; ++i) {
        workers_.emplace_back(&InferenceScheduler::worker_loop, this);
    }
}

InferenceScheduler::~InferenceScheduler() {
    stop_.store(true, std::memory_order_release);
    cancel_all();
    cv_.notify_all();
    for (auto& t : workers_) {
        if (t.joinable()) t.join();
    }
}

uint64_t InferenceScheduler::submit(TaskPriority priority,
                                    TaskGroup group,
                                    std::function<void(const std::atomic<bool>&)> fn) {
    const size_t idx = static_cast<size_t>(group);
    group_cancel_flag_[idx].store(false, std::memory_order_release);
    const uint64_t gen = group_gen_[idx].load(std::memory_order_acquire);
    const uint64_t seq = next_seq_.fetch_add(1, std::memory_order_relaxed);

    {
        std::lock_guard<std::mutex> lock(mu_);
        queue_.push(ScheduledTask{priority, group, seq, gen, std::move(fn)});
    }
    cv_.notify_one();
    return seq;
}

void InferenceScheduler::cancel_group(TaskGroup group) {
    const size_t idx = static_cast<size_t>(group);
    group_gen_[idx].fetch_add(1, std::memory_order_acq_rel);
    group_cancel_flag_[idx].store(true, std::memory_order_release);
}

void InferenceScheduler::cancel_all() {
    for (size_t i = 0; i < kNumGroups; ++i) {
        group_gen_[i].fetch_add(1, std::memory_order_acq_rel);
        group_cancel_flag_[i].store(true, std::memory_order_release);
    }
}

int32_t InferenceScheduler::recommended_inference_threads(TaskGroup group) const noexcept {
    int32_t base = max_threads_;
    const int32_t thermal = thermal_state_.load(std::memory_order_acquire);
    if (thermal >= 2) {
        base = std::max(1, base / 2);
    }
    switch (group) {
        case TaskGroup::STT:
            return std::max(2, base);
        case TaskGroup::TRANSLATION:
            return std::max(2, base);
        case TaskGroup::LLM:
            // Reserve headroom for STT so LLM never starves live speech recognition
            return std::max(1, base - 1);
        case TaskGroup::TTS:
            return std::max(1, base - 1);
        default:
            return 1;
    }
}

void InferenceScheduler::worker_loop() {
    while (!stop_.load(std::memory_order_acquire)) {
        ScheduledTask task;
        {
            std::unique_lock<std::mutex> lock(mu_);
            cv_.wait(lock, [this] { return stop_.load(std::memory_order_acquire) || !queue_.empty(); });
            if (stop_.load(std::memory_order_acquire)) break;
            task = std::move(const_cast<ScheduledTask&>(queue_.top()));
            queue_.pop();
        }

        const size_t idx = static_cast<size_t>(task.group);
        if (task.generation != group_gen_[idx].load(std::memory_order_acquire)) {
            continue; // Stale / cancelled before execution
        }
        if (task.fn) {
            task.fn(group_cancel_flag_[idx]);
        }
    }
}

} // namespace lingualive
