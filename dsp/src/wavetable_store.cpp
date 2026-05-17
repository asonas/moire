#include "moire/wavetable_store.hpp"

#include <span>

namespace moire {

void WavetableStore::loadWavetable(std::span<const float> data,
                                   std::size_t num_frames) noexcept {
  constexpr std::size_t N = kFrameSize;
  const std::size_t expected = num_frames * N;
  const std::size_t active = active_index_.load(std::memory_order_relaxed);
  const std::size_t inactive = 1 - active;
  TableSnapshot& dst = tables_[inactive];

  if (num_frames == 0 || num_frames > kMaxFrames || data.size() < expected) {
    dst.frames.clear();
    dst.num_frames = 0;
  } else {
    dst.frames.resize(num_frames);
    for (std::size_t f = 0; f < num_frames; ++f) {
      std::span<const float> frame_in{data.data() + f * N, N};
      build_band_limited_frame(frame_in, dst.frames[f]);
    }
    dst.num_frames = num_frames;
  }

  active_index_.store(inactive, std::memory_order_release);
}

}  // namespace moire
