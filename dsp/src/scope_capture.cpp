#include "moire/scope_capture.hpp"

#include <algorithm>
#include <cstring>

namespace moire {

void ScopeCapture::Trace::publish_into() noexcept {
  const std::uint32_t next = published_index_.load(std::memory_order_relaxed) ^ 1u;
  auto& dest = published_[next];

  const std::uint64_t end = ring_total_writes_;
  if (end == 0) {
    dest.fill(0.0f);
  } else {
    const std::uint64_t cap = static_cast<std::uint64_t>(kBufferSize);
    const std::uint64_t count64 = std::min(end, cap);
    const std::size_t count = static_cast<std::size_t>(count64);
    const std::uint64_t start = end - count64;
    dest.fill(0.0f);
    const std::size_t offset = kBufferSize - count;
    for (std::size_t i = 0; i < count; ++i) {
      dest[offset + i] = ring_[(start + i) % kBufferSize];
    }
  }

  published_index_.store(next, std::memory_order_release);
}

void ScopeCapture::reset() noexcept {
  for (auto& t : traces_) {
    t.ring_.fill(0.0f);
    t.ring_total_writes_ = 0;
    t.published_[0].fill(0.0f);
    t.published_[1].fill(0.0f);
    t.published_index_.store(0, std::memory_order_relaxed);
  }
}

void ScopeCapture::push(ScopeTraceId id, float sample) noexcept {
  auto& t = traces_[static_cast<std::size_t>(id)];
  const std::uint64_t idx = t.ring_total_writes_++;
  t.ring_[idx % kBufferSize] = sample;
}

void ScopeCapture::publish() noexcept {
  for (auto& t : traces_) {
    t.publish_into();
  }
}

bool ScopeCapture::copyTrace(ScopeTraceId id, std::span<float> dest) const noexcept {
  if (dest.empty() || dest.size() > kBufferSize) return false;

  const auto& t = traces_[static_cast<std::size_t>(id)];
  const std::uint32_t idx = t.published_index_.load(std::memory_order_acquire);
  const auto& src = t.published_[idx];

  const std::size_t n = dest.size();
  if (n == kBufferSize) {
    std::memcpy(dest.data(), src.data(), n * sizeof(float));
  } else {
    std::memcpy(dest.data(), src.data() + (kBufferSize - n), n * sizeof(float));
  }
  return true;
}

}  // namespace moire
