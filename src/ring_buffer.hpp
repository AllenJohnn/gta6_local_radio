#pragma once

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace lr {

#ifdef _MSC_VER
#pragma warning(push)
#pragma warning(disable : 4324) // structure padded due to cache-line alignas(64)
#endif

// Single-producer, single-consumer lock-free stereo f32 ring buffer.
// Capacity must be a power of 2 frames. 65536 frames @ 48 kHz = ~1.365 s (~512 KB).
template <size_t CapacityFrames = 65536>
class StereoRingBuffer {
    static_assert((CapacityFrames & (CapacityFrames - 1)) == 0, "CapacityFrames must be power of 2");
    static constexpr size_t kMask = CapacityFrames - 1;

public:
    StereoRingBuffer() = default;

    // Producer: push up to `frames` interleaved stereo f32 samples. Returns frames pushed.
    size_t push(const float* interleaved, size_t frames) noexcept {
        const uint32_t w = write_pos_.load(std::memory_order_relaxed);
        const uint32_t r = read_pos_.load(std::memory_order_acquire);
        const uint32_t used = w - r;
        const size_t free_frames = (used < CapacityFrames) ? (CapacityFrames - used) : 0;
        const size_t to_write = (frames < free_frames) ? frames : free_frames;
        if (to_write == 0) return 0;

        const size_t start = w & kMask;
        const size_t first = (std::min)(to_write, CapacityFrames - start);
        std::memcpy(&buf_[start * 2], interleaved, first * 2 * sizeof(float));
        const size_t second = to_write - first;
        if (second > 0) {
            std::memcpy(&buf_[0], interleaved + first * 2, second * 2 * sizeof(float));
        }

        write_pos_.store(w + static_cast<uint32_t>(to_write), std::memory_order_release);
        return to_write;
    }

    // Consumer (audio thread): pop `frames` into planar L, R, and mono buffers.
    // Returns false (and fills with silence) if fewer than `frames` are available.
    bool pop_planar(float* out_l, float* out_r, float* out_mono, size_t frames, float gain = 1.0f) noexcept {
        // Check if producer requested a flush (track skip / station switch)
        const uint32_t want_gen = flush_gen_.load(std::memory_order_acquire);
        if (want_gen != seen_gen_) {
            seen_gen_ = want_gen;
            read_pos_.store(write_pos_.load(std::memory_order_acquire), std::memory_order_release);
            primed_ = false;
            fade_pos_ = 0;
        }

        const uint32_t w = write_pos_.load(std::memory_order_acquire);
        const uint32_t r = read_pos_.load(std::memory_order_relaxed);
        const uint32_t avail = w - r;

        // Preroll (~40 ms = 1920 frames) avoids stutter right after a skip/start
        constexpr uint32_t kPreroll = 1920;
        if (!primed_) {
            if (avail < kPreroll) {
                std::memset(out_l, 0, frames * sizeof(float));
                std::memset(out_r, 0, frames * sizeof(float));
                std::memset(out_mono, 0, frames * sizeof(float));
                return false;
            }
            primed_ = true;
            fade_pos_ = 0;
        }

        if (avail < frames) {
            if (primed_) {
                underruns_.fetch_add(1, std::memory_order_relaxed);
            }
            primed_ = false;
            fade_pos_ = 0;
            std::memset(out_l, 0, frames * sizeof(float));
            std::memset(out_r, 0, frames * sizeof(float));
            std::memset(out_mono, 0, frames * sizeof(float));
            return false;
        }

        // Click-free 256-frame (~5.3 ms @ 48 kHz) linear fade-in after flush or underrun
        constexpr uint32_t kFadeInFrames = 256;
        const float safe_gain = (std::isfinite(gain) && gain >= 0.0f) ? gain : 0.0f;
        for (size_t i = 0; i < frames; ++i) {
            float ramp = 1.0f;
            if (fade_pos_ < kFadeInFrames) {
                ramp = static_cast<float>(fade_pos_) / static_cast<float>(kFadeInFrames);
                ++fade_pos_;
            }
            const float g = safe_gain * ramp;
            const size_t idx = ((r + i) & kMask) * 2;
            const float raw_l = buf_[idx];
            const float raw_r = buf_[idx + 1];
            const float l = (std::isfinite(raw_l) ? raw_l : 0.0f) * g;
            const float rr = (std::isfinite(raw_r) ? raw_r : 0.0f) * g;
            out_l[i] = l;
            out_r[i] = rr;
            out_mono[i] = (l + rr) * 0.5f;
        }

        read_pos_.store(r + static_cast<uint32_t>(frames), std::memory_order_release);
        return true;
    }

    // Producer: discard buffered audio (e.g., on track skip or station change).
    void request_flush() noexcept {
        flush_gen_.fetch_add(1, std::memory_order_release);
    }

    // Producer: how many frames are currently queued.
    uint32_t available() const noexcept {
        return write_pos_.load(std::memory_order_relaxed) - read_pos_.load(std::memory_order_acquire);
    }

    // Diagnostic counter of buffer underruns while actively primed.
    uint64_t underrun_count() const noexcept {
        return underruns_.load(std::memory_order_relaxed);
    }

    static constexpr size_t capacity() noexcept { return CapacityFrames; }

private:
    alignas(64) float buf_[CapacityFrames * 2]{};
    alignas(64) std::atomic<uint32_t> write_pos_{0};
    alignas(64) std::atomic<uint32_t> read_pos_{0};
    alignas(64) std::atomic<uint32_t> flush_gen_{0};
    std::atomic<uint64_t> underruns_{0};
    uint32_t seen_gen_{0};
    uint32_t fade_pos_{0};
    bool primed_{false};
};

#ifdef _MSC_VER
#pragma warning(pop)
#endif

} // namespace lr
