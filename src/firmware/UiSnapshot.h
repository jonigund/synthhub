#pragma once

#include <array>
#include <atomic>
#include <cstddef>
#include <utility>

namespace cartucho {

// One audio-thread publisher and one UI-thread reader. A busy reader makes the
// producer skip a frame instead of blocking or touching memory being copied.
template <typename Snapshot> class UiSnapshotChannel {
  public:
    template <typename Initialize> void initialize(Initialize &&initialize) {
        for (auto &snapshot : snapshots_)
            std::forward<Initialize>(initialize)(snapshot);
    }

    template <typename Fill> bool publish(Fill &&fill) noexcept {
        const int current = published_.load(std::memory_order_relaxed);
        const int next = 1 - current;
        if (reading_.load(std::memory_order_acquire) == next)
            return false;
        std::forward<Fill>(fill)(snapshots_[static_cast<size_t>(next)]);
        published_.store(next, std::memory_order_release);
        return true;
    }

    template <typename Copy> void consume(Copy &&copy) noexcept {
        const int index = published_.load(std::memory_order_acquire);
        reading_.store(index, std::memory_order_release);
        if (published_.load(std::memory_order_acquire) == index)
            std::forward<Copy>(copy)(snapshots_[static_cast<size_t>(index)]);
        reading_.store(-1, std::memory_order_release);
    }

  private:
    std::array<Snapshot, 2> snapshots_{};
    std::atomic<int> published_{0};
    std::atomic<int> reading_{-1};
};

} // namespace cartucho
