#include "moire/wavetable_voice.hpp"

#include <algorithm>
#include <array>
#include <cmath>

#include "moire/mipmap.hpp"

namespace moire {

namespace {
// 膝点 k = 0.5 - 0.5*amount*kBendRange を (0.255, 0.745) に収め degenerate を避ける。
// phase_distort と warp_rate で共有する。
constexpr double kBendRange = 0.49;
}  // namespace

double phase_distort(double phase, double amount) noexcept {
  if (amount == 0.0) return phase;
  // 膝点 k を amount で動かす区分線形 bend。[0,k]→[0,0.5], [k,1]→[0.5,1]。
  // k=0.5 で恒等。amount で k を端へ寄せ、波形の前半/後半を圧縮・伸長する。
  const double k = 0.5 - 0.5 * amount * kBendRange;
  return phase < k ? 0.5 * phase / k
                   : 0.5 + 0.5 * (phase - k) / (1.0 - k);
}

double warp_rate(double warp) noexcept {
  // 膝の最大傾き。短い側の区間 (長さ k_min = 0.5 - 0.5*|warp|*kBendRange) を
  // 出力 0.5 に写すので傾き = 0.5 / k_min = 1 / (1 - |warp|*kBendRange)。
  const double a = std::abs(std::clamp(warp, -1.0, 1.0));
  return 1.0 / (1.0 - a * kBendRange);
}

double mip_phase_rate(double inc, double ratio, double warp, double dpm) noexcept {
  return std::abs(inc + dpm) * ratio * warp_rate(warp);
}

double sync_ratio(double amount) noexcept {
  constexpr double kSyncMax = 8.0;
  if (amount <= 0.0) return 1.0;
  return 1.0 + amount * (kSyncMax - 1.0);
}

double phase_sync(double phase, double amount) noexcept {
  if (amount <= 0.0) return phase;
  const double r = phase * sync_ratio(amount);
  return r - std::floor(r);
}

void WavetableVoice::setSampleRate(double sr) noexcept {
  sample_rate_ = sr > 0.0 ? sr : 48000.0;
}

void WavetableVoice::setFrequency(double hz) noexcept {
  if (hz < 0.0) hz = 0.0;
  phase_increment_.store(hz / sample_rate_, std::memory_order_relaxed);
}

void WavetableVoice::setFramePosition(double position) noexcept {
  frame_position_.store(position, std::memory_order_relaxed);
}

void WavetableVoice::setPhaseWarp(double warp) noexcept {
  phase_warp_.store(std::clamp(warp, -1.0, 1.0), std::memory_order_relaxed);
}

double WavetableVoice::phaseWarp() const noexcept {
  return phase_warp_.load(std::memory_order_relaxed);
}

void WavetableVoice::setSyncAmount(double sync) noexcept {
  sync_amount_.store(std::clamp(sync, 0.0, 1.0), std::memory_order_relaxed);
}

double WavetableVoice::syncAmount() const noexcept {
  return sync_amount_.load(std::memory_order_relaxed);
}

void WavetableVoice::resetPhase() noexcept {
  phase_ = 0.0;
}

float WavetableVoice::processSample(const WavetableStore& store) noexcept {
  return processSample(store, 1.0, 0.0);
}

float WavetableVoice::processSample(const WavetableStore& store,
                                    double pitch_factor,
                                    double frame_position_offset) noexcept {
  return processSample(store, pitch_factor, frame_position_offset,
                       phase_warp_.load(std::memory_order_relaxed),
                       sync_amount_.load(std::memory_order_relaxed));
}

float WavetableVoice::processSample(const WavetableStore& store,
                                    double pitch_factor,
                                    double frame_position_offset,
                                    double warp) noexcept {
  return processSample(store, pitch_factor, frame_position_offset, warp,
                       sync_amount_.load(std::memory_order_relaxed));
}

float WavetableVoice::processSample(const WavetableStore& store,
                                    double pitch_factor,
                                    double frame_position_offset,
                                    double warp,
                                    double sync) noexcept {
  return processSample(store, pitch_factor, frame_position_offset, warp, sync, 0.0);
}

float WavetableVoice::processSample(const WavetableStore& store,
                                    double pitch_factor,
                                    double frame_position_offset,
                                    double warp,
                                    double sync,
                                    double phase_mod) noexcept {
  const std::size_t i = store.activeIndex();
  const TableSnapshot& snap = store.snapshot(i);
  if (snap.num_frames == 0) return 0.0f;

  const double sync_amt = std::clamp(sync, 0.0, 1.0);
  const double ratio = sync_ratio(sync_amt);
  const double clamped_warp = std::clamp(warp, -1.0, 1.0);

  const double effective_phase_inc =
      phase_increment_.load(std::memory_order_relaxed) * pitch_factor;
  // sync(ratio)・warp(膝の傾き)・FM(dpm) で読み出しレートが上がる分だけ
  // mip 選択もスケールしてエイリアスを抑える。いずれも 0 で従来挙動と一致。
  const double dpm = phase_mod - last_phase_mod_;
  last_phase_mod_ = phase_mod;
  const double phi_abs = mip_phase_rate(effective_phase_inc, ratio, clamped_warp, dpm);
  double level_f = 0.0;
  if (phi_abs > 0.0) {
    level_f = std::log2(static_cast<double>(kFrameSize) * phi_abs);
  }
  level_f = std::clamp(level_f, 0.0, static_cast<double>(kNumMipLevels - 1));
  const std::size_t l0 = static_cast<std::size_t>(level_f);
  const std::size_t l1 = std::min(l0 + 1, kNumMipLevels - 1);
  const float lblend = static_cast<float>(level_f - static_cast<double>(l0));

  const double max_pos = static_cast<double>(snap.num_frames - 1);
  double effective_frame =
      frame_position_.load(std::memory_order_relaxed) + frame_position_offset;
  effective_frame = std::clamp(effective_frame, 0.0, max_pos);
  const std::size_t f0 = static_cast<std::size_t>(effective_frame);
  const std::size_t f1 = std::min(f0 + 1, snap.num_frames - 1);
  const float fblend = static_cast<float>(effective_frame - static_cast<double>(f0));

  // FM: 位相変調オフセットを加えて [0,1) にラップする。phase_mod=0 は恒等。
  double pm_phase = phase_ + phase_mod;
  pm_phase -= std::floor(pm_phase);
  // sync で位相をラップしてから bend を掛ける。sync=0 / warp=0 はそれぞれ恒等。
  const double read_phase = phase_distort(phase_sync(pm_phase, sync_amt), clamped_warp);
  const double idx_f = read_phase * static_cast<double>(kFrameSize);
  // frac は wrap 前の整数部から求める。read_phase が fp 丸めで 1.0 になると
  // idx_f == kFrameSize となり、i0 を剰余で wrap した後に引くと frac が巨大化するため。
  const std::size_t idx_int = static_cast<std::size_t>(idx_f);
  const float frac = static_cast<float>(idx_f - static_cast<double>(idx_int));
  const std::size_t i0 = idx_int % kFrameSize;
  const std::size_t i1 = (i0 + 1) % kFrameSize;

  auto lerp_phase = [&](const std::array<float, kFrameSize>& lvl) noexcept {
    return lvl[i0] * (1.0f - frac) + lvl[i1] * frac;
  };

  const float f0l0 = lerp_phase(snap.frames[f0].levels[l0]);
  const float f1l0 = lerp_phase(snap.frames[f1].levels[l0]);
  const float f0l1 = lerp_phase(snap.frames[f0].levels[l1]);
  const float f1l1 = lerp_phase(snap.frames[f1].levels[l1]);
  const float frame_blend_l0 = f0l0 * (1.0f - fblend) + f1l0 * fblend;
  const float frame_blend_l1 = f0l1 * (1.0f - fblend) + f1l1 * fblend;
  const float out = frame_blend_l0 * (1.0f - lblend) + frame_blend_l1 * lblend;

  phase_ += effective_phase_inc;
  while (phase_ >= 1.0) phase_ -= 1.0;
  while (phase_ < 0.0) phase_ += 1.0;
  return out;
}

}  // namespace moire
