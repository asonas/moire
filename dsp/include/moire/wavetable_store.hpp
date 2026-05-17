#pragma once

#include <array>
#include <atomic>
#include <cstddef>
#include <span>
#include <vector>

#include "moire/frame_constants.hpp"
#include "moire/mipmap.hpp"

namespace moire {

struct TableSnapshot {
  std::vector<FrameMipmap> frames;
  std::size_t num_frames = 0;
};

// 共有可能な wavetable storage。
// 1 つの main thread (writer) と複数の RT thread (reader) を想定する。
// release/acquire で 2 面スナップショットを安全に切り替える。
class WavetableStore {
public:
  WavetableStore() = default;
  WavetableStore(const WavetableStore&) = delete;
  WavetableStore& operator=(const WavetableStore&) = delete;
  WavetableStore(WavetableStore&&) = delete;
  WavetableStore& operator=(WavetableStore&&) = delete;

  // Main thread only. 同時に複数スレッドから呼ばないこと (single writer 前提)。
  // 失敗時 (num_frames 範囲外 / data 長不足) は active snapshot を空にする。
  void loadWavetable(std::span<const float> data, std::size_t num_frames) noexcept;

  // RT thread から呼ぶ。最新公開済みスナップショットへの参照を返す。
  std::size_t activeIndex() const noexcept {
    return active_index_.load(std::memory_order_acquire);
  }
  const TableSnapshot& snapshot(std::size_t i) const noexcept { return tables_[i]; }
  std::size_t numFrames() const noexcept {
    return snapshot(activeIndex()).num_frames;
  }

private:
  std::array<TableSnapshot, 2> tables_;
  std::atomic<std::size_t> active_index_{0};
};

}  // namespace moire
