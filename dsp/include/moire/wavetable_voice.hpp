#pragma once

#include <atomic>
#include <cstddef>

#include "moire/frame_constants.hpp"
#include "moire/wavetable_store.hpp"

namespace moire {

// 位相歪み (Phase Distortion / Serum kPD_OSC 相当)。
// phase ([0,1)) を単調なワープ関数で写し、波形の読み出しポインタを歪ませて倍音を足す。
// amount は bipolar [-1, 1]、0 で恒等 (k=0.5)。基本周期 (周波数) は変えない。
double phase_distort(double phase, double amount) noexcept;

// phase_distort の膝の最大傾き = warp による局所読み出しレート倍率のピーク。
// warp=0 で 1.0、|warp| が大きいほど > 1。mip 選択のエイリアス補正に使う (符号対称)。
double warp_rate(double warp) noexcept;

// mip 選択に渡す実効読み出しレート magnitude。
// sync(ratio)・warp(warp_rate)・FM(dpm = phase_mod の前サンプルからの差分) を勘案し、
// 瞬間読み出し位相の進み |inc + dpm| * ratio * warp_rate(warp) を返す。
// warp=0・ratio=1・dpm=0 で |inc| と一致 (従来挙動)。
double mip_phase_rate(double inc, double ratio, double warp, double dpm) noexcept;

// ハードシンク (Serum kSync 相当)。amount unipolar [0,1] を読み出しレート倍率に写す。
// amount<=0 で 1 (恒等)、amount=1 で最大倍率。
double sync_ratio(double amount) noexcept;

// ハードシンク。読み出し位相を frac(phase * sync_ratio(amount)) に写す。
// 基本周期ごとに波形を複数回読み直し倍音を足す。基本周波数は不変。
double phase_sync(double phase, double amount) noexcept;

class WavetableVoice {
public:
  WavetableVoice() = default;

  void setSampleRate(double sr) noexcept;
  void setFrequency(double hz) noexcept;
  void setFramePosition(double position) noexcept;
  void setPhaseWarp(double warp) noexcept;  // clamp [-1, 1]。0 = 歪みなし。
  void setSyncAmount(double sync) noexcept;  // clamp [0, 1]。0 = シンクなし。
  void resetPhase() noexcept;

  double phaseWarp() const noexcept;  // Observation (test 用)
  double syncAmount() const noexcept;  // Observation (test 用)

  // RT thread から呼ぶ。store の active snapshot を tri-linear で参照する。
  float processSample(const WavetableStore& store) noexcept;

  // RT thread。pitch_factor は phase_increment への倍率 (1.0 = 変調なし)、
  // frame_position_offset は frame_position に加算するオフセット (0.0 = 変調なし)。
  // phase warp は内部 atomic を使う。
  float processSample(const WavetableStore& store,
                      double pitch_factor,
                      double frame_position_offset) noexcept;

  // RT thread。warp を明示的に渡す版。LFO / mod matrix 変調用。sync は内部 atomic を使う。
  float processSample(const WavetableStore& store,
                      double pitch_factor,
                      double frame_position_offset,
                      double warp) noexcept;

  // RT thread。warp と sync を明示的に渡す版。LFO / mod matrix 変調用。
  float processSample(const WavetableStore& store,
                      double pitch_factor,
                      double frame_position_offset,
                      double warp,
                      double sync) noexcept;

  // RT thread。phase_mod は読み出し位相に加える位相変調オフセット (FM 入力)。
  // 別オシレータの出力を毎サンプル渡して osc 間 FM (kFM_OSC2) を作る。0 = 変調なし。
  float processSample(const WavetableStore& store,
                      double pitch_factor,
                      double frame_position_offset,
                      double warp,
                      double sync,
                      double phase_mod) noexcept;

private:
  double sample_rate_ = 48000.0;
  double phase_ = 0.0;
  double last_phase_mod_ = 0.0;  // 前サンプルの phase_mod。FM の瞬間レート (dpm) 算出用。
  std::atomic<double> phase_increment_{0.0};
  std::atomic<double> frame_position_{0.0};
  std::atomic<double> phase_warp_{0.0};
  std::atomic<double> sync_amount_{0.0};
};

}  // namespace moire
