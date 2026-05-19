#pragma once

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <span>

namespace moire {

enum class ScopeTraceId : std::uint8_t { OutL = 0, OutR = 1, Osc1 = 2, Osc2 = 3 };

// Lock-free scope capture for RT writer + main-thread reader.
// RT: push() per sample, publish() once per audio block.
// Main: copyTrace() reads the latest published snapshot.
class ScopeCapture {
 public:
  static constexpr std::size_t kBufferSize = 512;

  void reset() noexcept;
  void push(ScopeTraceId id, float sample) noexcept;
  void publish() noexcept;
  bool copyTrace(ScopeTraceId id, std::span<float> dest) const noexcept;

 private:
  struct Trace {
    std::array<float, kBufferSize> ring_{};
    std::uint64_t ring_total_writes_ = 0;
    std::array<float, kBufferSize> published_[2]{};
    std::atomic<std::uint32_t> published_index_{0};

    void publish_into() noexcept;
  };

  std::array<Trace, 4> traces_{};
};

}  // namespace moire
