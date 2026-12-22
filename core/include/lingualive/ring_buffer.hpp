#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace lingualive {

/**
 * Lock-free Single-Producer Single-Consumer (SPSC) ring buffer for realtime audio PCM.
 * Wait-free and allocation-free on push/pop so it is safe to call from AVAudioEngine / Oboe RT callbacks.
 */
class AudioRingBuffer {
public:
    explicit AudioRingBuffer(size_t capacity_samples)
        : capacity_(next_power_of_two(capacity_samples)),
          mask_(capacity_ - 1),
          buffer_(capacity_, 0.0f) {}

    size_t push(const float* data, size_t count) noexcept {
        if (!data || count == 0) return 0;
        const size_t w = write_idx_.load(std::memory_order_relaxed);
        const size_t r = read_idx_.load(std::memory_order_acquire);
        const size_t avail = capacity_ - (w - r);
        const size_t to_write = count < avail ? count : avail;

        for (size_t i = 0; i < to_write; ++i) {
            buffer_[(w + i) & mask_] = data[i];
        }
        write_idx_.store(w + to_write, std::memory_order_release);

        if (to_write < count) {
            overruns_.fetch_add(1, std::memory_order_relaxed);
            dropped_samples_.fetch_add(count - to_write, std::memory_order_relaxed);
        }
        return to_write;
    }

    size_t pop(float* out, size_t max_count) noexcept {
        if (!out || max_count == 0) return 0;
        const size_t r = read_idx_.load(std::memory_order_relaxed);
        const size_t w = write_idx_.load(std::memory_order_acquire);
        const size_t avail = w - r;
        const size_t to_read = max_count < avail ? max_count : avail;

        for (size_t i = 0; i < to_read; ++i) {
            out[i] = buffer_[(r + i) & mask_];
        }
        read_idx_.store(r + to_read, std::memory_order_release);
        return to_read;
    }

    size_t available_read() const noexcept {
        return write_idx_.load(std::memory_order_acquire) - read_idx_.load(std::memory_order_relaxed);
    }

    size_t capacity() const noexcept { return capacity_; }
    uint64_t overruns() const noexcept { return overruns_.load(std::memory_order_relaxed); }
    uint64_t dropped_samples() const noexcept { return dropped_samples_.load(std::memory_order_relaxed); }

    void clear() noexcept {
        read_idx_.store(write_idx_.load(std::memory_order_acquire), std::memory_order_release);
    }

private:
    static size_t next_power_of_two(size_t n) noexcept {
        if (n < 1024) n = 1024;
        size_t p = 1;
        while (p < n) p <<= 1;
        return p;
    }

    const size_t capacity_;
    const size_t mask_;
    std::vector<float> buffer_;
    alignas(64) std::atomic<size_t> write_idx_{0};
    alignas(64) std::atomic<size_t> read_idx_{0};
    std::atomic<uint64_t> overruns_{0};
    std::atomic<uint64_t> dropped_samples_{0};
};

} // namespace lingualive
