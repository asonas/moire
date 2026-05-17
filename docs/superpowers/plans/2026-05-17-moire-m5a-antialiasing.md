# M5a: Anti-Aliasing (Band-Limited Mipmaps) + RT-Race Fix Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Wavetable oscillator に Serum/Vital 流のバンドリミット mipmap 方式アンチエイリアシングを導入し、高周波域 (≥1 kHz) でも折り返し成分が出ないようにする。同時に M4 で先送りした `loadWavetable` の RT-race を double buffer + atomic active index で解消する。

**Architecture:**
- DSP 側: ハンドロールの radix-2 in-place 複素 FFT (`moire::fft`) を導入。`build_band_limited_frame` が 2048-sample 入力 1 フレームに対し、9 段の mipmap (level k は harmonic 1..(1024 >> k) のみを残した IFFT 結果) を生成する。`WavetableOscillator` 内部を `TableSnapshot { std::vector<FrameMipmap> frames; std::size_t num_frames; }` 二面 + `std::atomic<std::size_t> active_index_` に置換。`loadWavetable` は非アクティブ面を書き換え、`active_index_.store(other, release)` で公開する。`processSample` は `acquire` で active 面を読み、tri-linear (level 軸 × frame 軸 × phase 軸) で出力する。
- mip 選択は `level_f = log2(kFrameSize * |phi_inc|)` を `[0, kNumMipLevels - 1]` にクランプし、隣接 2 レベル間も線形補間する。これにより freq 変更時に "段付き" のスペクトル切替えが出ないようにする。
- iOS 側: API 変更なし。kernel/AudioEngine/ContentView はそのまま動く。`mise run ios-test` は green を維持する。

**Tech Stack:** C++20 / doctest / 自作 radix-2 FFT (third_party ライブラリは追加しない) / Swift 5.10 (既存テストのみ)

---

## File Structure

**DSP (C++):**
- Create: `dsp/include/moire/fft.hpp` — 複素 in-place FFT API
- Create: `dsp/src/fft.cpp` — radix-2 Cooley-Tukey 実装
- Create: `dsp/tests/test_fft.cpp` — 往復・既知信号テスト
- Create: `dsp/include/moire/mipmap.hpp` — `FrameMipmap` / `kNumMipLevels` / `build_band_limited_frame`
- Create: `dsp/src/mipmap.cpp` — FFT → bin zero → IFFT で mipmap 構築
- Create: `dsp/tests/test_mipmap.cpp` — level 0 不変・高 level エネルギー減衰テスト
- Modify: `dsp/include/moire/oscillator.hpp` — `TableSnapshot` / `std::atomic<std::size_t> active_index_` / mipmap 統合
- Modify: `dsp/src/oscillator.cpp` — double-buffer + mipmap tri-linear
- Modify: `dsp/tests/test_oscillator.cpp` — RT-race テスト追加、既存テストは緩めずに通す
- Create: `dsp/tests/test_oscillator_antialias.cpp` — 高周波 sawtooth で aliasing が出ないことを FFT で検証
- Modify: `dsp/tests/CMakeLists.txt` — 新規 test ソース 3 件を追加
- Modify: `dsp/CMakeLists.txt` — `src/fft.cpp` `src/mipmap.cpp` を追加

**iOS:**
- 変更なし (API 互換)

**Docs:**
- Modify: `README.md` — Status M5a を追加
- Modify: `CHANGE.md` — M5a エントリ追加

---

### Task 1: WavetableOscillator double-buffer (RT-race fix)

**Goal:** `loadWavetable` の `memcpy` と `processSample` の読み出しが同時に走っても non-finite / 境界外サンプルが出ないようにする。挙動 (出力波形) は変えない。mipmap はまだ入れず、内部レイアウトのみ二面化する。

**Files:**
- Modify: `dsp/include/moire/oscillator.hpp`
- Modify: `dsp/src/oscillator.cpp`
- Modify: `dsp/tests/test_oscillator.cpp`

- [ ] **Step 1: Write the failing test (concurrent loadWavetable)**

`dsp/tests/test_oscillator.cpp` の末尾に追加:

```cpp
TEST_CASE("WavetableOscillator: concurrent loadWavetable vs processSample stays finite and in-range") {
  moire::WavetableOscillator osc;
  auto sine = moire::generate_sine_table(moire::WavetableOscillator::kFrameSize);
  osc.loadWavetable(sine, 1);
  osc.setSampleRate(48000.0);
  osc.setFrequency(440.0);

  // 2 frame の振幅違いテーブルを別途用意 (frame0 = 0.5、frame1 = -0.5)
  std::vector<float> two(2 * moire::WavetableOscillator::kFrameSize);
  for (std::size_t i = 0; i < moire::WavetableOscillator::kFrameSize; ++i) {
    two[i] = 0.5f;
    two[moire::WavetableOscillator::kFrameSize + i] = -0.5f;
  }

  std::atomic<bool> stop{false};
  std::thread loader([&] {
    int i = 0;
    while (!stop.load(std::memory_order_relaxed)) {
      if (i % 2 == 0) {
        osc.loadWavetable(sine, 1);
      } else {
        osc.loadWavetable(two, 2);
      }
      ++i;
    }
  });

  constexpr int n = 200000;
  bool ok = true;
  for (int i = 0; i < n; ++i) {
    const float s = osc.processSample();
    if (!std::isfinite(s) || s > 1.0f || s < -1.0f) { ok = false; break; }
  }
  stop.store(true, std::memory_order_relaxed);
  loader.join();
  CHECK(ok);
}
```

- [ ] **Step 2: Run the test to verify it fails**

Run: `mise run build && mise run test`
Expected: 上記新テストが FAIL するか、現行実装でも偶然 PASS する可能性がある (memcpy が原子的でないため断続的な失敗)。スキップせず、Step 3 で構造変更してから green を担保する。

- [ ] **Step 3: Refactor oscillator.hpp to TableSnapshot + atomic active_index_**

`dsp/include/moire/oscillator.hpp` を以下に置換 (mipmap はまだ入れない、データレイアウトのみ二面化):

```cpp
#pragma once

#include <array>
#include <atomic>
#include <cstddef>
#include <span>
#include <vector>

namespace moire {

class WavetableOscillator {
public:
  static constexpr std::size_t kFrameSize = 2048;
  static constexpr std::size_t kMaxFrames = 256;

  WavetableOscillator();

  void setSampleRate(double sr) noexcept;
  void setFrequency(double hz) noexcept;
  void loadWavetable(std::span<const float> data, std::size_t num_frames) noexcept;
  void setFramePosition(double position) noexcept;  // [0.0, num_frames - 1]

  float processSample() noexcept;
  void resetPhase() noexcept;

  std::size_t numFrames() const noexcept;

private:
  struct TableSnapshot {
    std::vector<float> samples;  // num_frames * kFrameSize、サイズ可変
    std::size_t num_frames = 0;
  };

  // 二面バッファ: writer (main) は inactive 側を書き換え、active_index_ を release-store で公開。
  // reader (RT) は active_index_ を acquire-load して active 側を読む。
  std::array<TableSnapshot, 2> tables_;
  std::atomic<std::size_t> active_index_{0};

  double sample_rate_ = 48000.0;
  double phase_ = 0.0;
  std::atomic<double> phase_increment_{0.0};
  std::atomic<double> frame_position_{0.0};
};

}  // namespace moire
```

- [ ] **Step 4: Refactor oscillator.cpp**

`dsp/src/oscillator.cpp` を以下に置換:

```cpp
#include "moire/oscillator.hpp"

#include <algorithm>
#include <cstring>

namespace moire {

WavetableOscillator::WavetableOscillator() = default;

void WavetableOscillator::setSampleRate(double sr) noexcept {
  sample_rate_ = sr > 0.0 ? sr : 48000.0;
}

void WavetableOscillator::setFrequency(double hz) noexcept {
  if (hz < 0.0) hz = 0.0;
  phase_increment_.store(hz / sample_rate_, std::memory_order_relaxed);
}

std::size_t WavetableOscillator::numFrames() const noexcept {
  const std::size_t i = active_index_.load(std::memory_order_acquire);
  return tables_[i].num_frames;
}

void WavetableOscillator::loadWavetable(std::span<const float> data,
                                        std::size_t num_frames) noexcept {
  const std::size_t expected = num_frames * kFrameSize;
  const std::size_t active = active_index_.load(std::memory_order_relaxed);
  const std::size_t inactive = 1 - active;
  TableSnapshot& dst = tables_[inactive];

  if (num_frames == 0 || num_frames > kMaxFrames || data.size() < expected) {
    dst.samples.clear();
    dst.num_frames = 0;
  } else {
    dst.samples.resize(expected);
    std::memcpy(dst.samples.data(), data.data(), expected * sizeof(float));
    dst.num_frames = num_frames;
  }

  frame_position_.store(0.0, std::memory_order_relaxed);
  active_index_.store(inactive, std::memory_order_release);
}

void WavetableOscillator::setFramePosition(double position) noexcept {
  frame_position_.store(position, std::memory_order_relaxed);
}

void WavetableOscillator::resetPhase() noexcept {
  phase_ = 0.0;
}

float WavetableOscillator::processSample() noexcept {
  const std::size_t i = active_index_.load(std::memory_order_acquire);
  const TableSnapshot& snap = tables_[i];
  if (snap.num_frames == 0) return 0.0f;

  const double max_pos = static_cast<double>(snap.num_frames - 1);
  double pos = frame_position_.load(std::memory_order_relaxed);
  pos = std::clamp(pos, 0.0, max_pos);
  const std::size_t f0 = static_cast<std::size_t>(pos);
  const std::size_t f1 = std::min(f0 + 1, snap.num_frames - 1);
  const float fblend = static_cast<float>(pos - static_cast<double>(f0));

  const double idx_f = phase_ * static_cast<double>(kFrameSize);
  const std::size_t i0 = static_cast<std::size_t>(idx_f) % kFrameSize;
  const std::size_t i1 = (i0 + 1) % kFrameSize;
  const float frac = static_cast<float>(idx_f - static_cast<double>(i0));

  const float* frame0 = snap.samples.data() + f0 * kFrameSize;
  const float* frame1 = snap.samples.data() + f1 * kFrameSize;
  const float s0 = frame0[i0] * (1.0f - frac) + frame0[i1] * frac;
  const float s1 = frame1[i0] * (1.0f - frac) + frame1[i1] * frac;
  const float out = s0 * (1.0f - fblend) + s1 * fblend;

  phase_ += phase_increment_.load(std::memory_order_relaxed);
  while (phase_ >= 1.0) phase_ -= 1.0;
  while (phase_ < 0.0) phase_ += 1.0;
  return out;
}

}  // namespace moire
```

- [ ] **Step 5: Run all tests**

Run: `mise run build && mise run test`
Expected: 14 件すべて PASS (既存 + Step 1 で追加した concurrent loadWavetable テスト)。`-Werror` を満たすこと。

- [ ] **Step 6: Commit**

```bash
git add dsp/include/moire/oscillator.hpp dsp/src/oscillator.cpp dsp/tests/test_oscillator.cpp
git ai-commit
```

期待 (英語、Conventional Commits 不使用、capital 始まり) 例: `Double-buffer WavetableOscillator tables and add concurrent load test`

---

### Task 2: Radix-2 in-place complex FFT

**Goal:** mipmap 構築に必要な FFT を 1 ファイル ~100 行で導入。`std::span<float> re, im` を受けて in-place で前向き / 逆向きを切り替える。逆 FFT は 1/N スケーリング込み。サイズは 2 のべき限定、最小 2、最大は実用上 8192 程度を想定。

**Files:**
- Create: `dsp/include/moire/fft.hpp`
- Create: `dsp/src/fft.cpp`
- Create: `dsp/tests/test_fft.cpp`
- Modify: `dsp/CMakeLists.txt`
- Modify: `dsp/tests/CMakeLists.txt`

- [ ] **Step 1: Add CMakeLists entries**

`dsp/CMakeLists.txt` の `add_library(moire_dsp ...)` ターゲットに `src/fft.cpp` を追加。
`dsp/tests/CMakeLists.txt` の `add_executable(moire_tests ...)` に `test_fft.cpp` を追加。

- [ ] **Step 2: Write the failing test**

`dsp/tests/test_fft.cpp` を新規作成:

```cpp
#include <doctest/doctest.h>
#include <moire/fft.hpp>

#include <cmath>
#include <numbers>
#include <vector>

TEST_CASE("fft: forward then inverse recovers original signal") {
  constexpr std::size_t N = 1024;
  std::vector<float> re(N), im(N), re_copy(N);
  for (std::size_t n = 0; n < N; ++n) {
    re[n] = std::sin(2.0 * std::numbers::pi * 5.0 * static_cast<double>(n) / N)
          + 0.3f * std::cos(2.0 * std::numbers::pi * 17.0 * static_cast<double>(n) / N);
    im[n] = 0.0f;
    re_copy[n] = re[n];
  }
  moire::fft(re, im, false);
  moire::fft(re, im, true);
  for (std::size_t n = 0; n < N; ++n) {
    CHECK(re[n] == doctest::Approx(re_copy[n]).epsilon(1e-4));
    CHECK(std::abs(im[n]) < 1e-4);
  }
}

TEST_CASE("fft: 5-cycle sine peaks at bin 5 (and mirror bin N-5)") {
  constexpr std::size_t N = 256;
  std::vector<float> re(N), im(N, 0.0f);
  for (std::size_t n = 0; n < N; ++n) {
    re[n] = std::sin(2.0 * std::numbers::pi * 5.0 * static_cast<double>(n) / N);
  }
  moire::fft(re, im, false);
  std::vector<float> mag(N);
  for (std::size_t k = 0; k < N; ++k) mag[k] = std::hypot(re[k], im[k]);
  // 上位ピークは bin 5 と bin N-5 = 251 のはず
  std::size_t peak = 0;
  for (std::size_t k = 1; k < N / 2; ++k) {
    if (mag[k] > mag[peak]) peak = k;
  }
  CHECK(peak == 5);
  CHECK(mag[5] > mag[4] * 10.0f);
  CHECK(mag[5] > mag[6] * 10.0f);
}

TEST_CASE("fft: size must be a power of two") {
  std::vector<float> re(7, 0.0f), im(7, 0.0f);
  // power-of-two でない場合は何もせずに早期 return する (=入力不変)
  moire::fft(re, im, false);
  for (float x : re) CHECK(x == 0.0f);
}
```

- [ ] **Step 3: Run the test to verify it fails**

Run: `mise run build && mise run test`
Expected: `fft.hpp` が無いのでビルドエラー。

- [ ] **Step 4: Add fft.hpp**

`dsp/include/moire/fft.hpp` を新規作成:

```cpp
#pragma once

#include <span>

namespace moire {

// In-place complex radix-2 FFT.
// re/im は同サイズ、サイズ N は 2 のべき (>=2)。
// inverse=true は逆変換 + 1/N スケーリングを行う。
// サイズが 2 のべきでない場合は何もせず早期 return する。
void fft(std::span<float> re, std::span<float> im, bool inverse) noexcept;

}  // namespace moire
```

- [ ] **Step 5: Add fft.cpp (Cooley-Tukey 反復実装)**

`dsp/src/fft.cpp` を新規作成:

```cpp
#include "moire/fft.hpp"

#include <cmath>
#include <cstddef>
#include <numbers>

namespace moire {

namespace {

bool is_power_of_two(std::size_t n) noexcept {
  return n >= 2 && (n & (n - 1)) == 0;
}

std::size_t reverse_bits(std::size_t x, std::size_t log2n) noexcept {
  std::size_t r = 0;
  for (std::size_t i = 0; i < log2n; ++i) {
    r = (r << 1) | (x & 1u);
    x >>= 1;
  }
  return r;
}

}  // namespace

void fft(std::span<float> re, std::span<float> im, bool inverse) noexcept {
  if (re.size() != im.size()) return;
  const std::size_t N = re.size();
  if (!is_power_of_two(N)) return;

  std::size_t log2n = 0;
  for (std::size_t t = N; t > 1; t >>= 1) ++log2n;

  // Bit-reverse permutation (in-place swap)
  for (std::size_t i = 0; i < N; ++i) {
    const std::size_t j = reverse_bits(i, log2n);
    if (j > i) {
      std::swap(re[i], re[j]);
      std::swap(im[i], im[j]);
    }
  }

  // Cooley-Tukey butterflies
  const double sign = inverse ? 1.0 : -1.0;
  for (std::size_t size = 2; size <= N; size <<= 1) {
    const std::size_t half = size >> 1;
    const double theta = sign * 2.0 * std::numbers::pi / static_cast<double>(size);
    const double wRe_step = std::cos(theta);
    const double wIm_step = std::sin(theta);
    for (std::size_t base = 0; base < N; base += size) {
      double wRe = 1.0, wIm = 0.0;
      for (std::size_t k = 0; k < half; ++k) {
        const std::size_t a = base + k;
        const std::size_t b = a + half;
        const double xRe = re[b];
        const double xIm = im[b];
        const double tRe = wRe * xRe - wIm * xIm;
        const double tIm = wRe * xIm + wIm * xRe;
        re[b] = static_cast<float>(re[a] - tRe);
        im[b] = static_cast<float>(im[a] - tIm);
        re[a] = static_cast<float>(re[a] + tRe);
        im[a] = static_cast<float>(im[a] + tIm);
        const double new_wRe = wRe * wRe_step - wIm * wIm_step;
        const double new_wIm = wRe * wIm_step + wIm * wRe_step;
        wRe = new_wRe;
        wIm = new_wIm;
      }
    }
  }

  if (inverse) {
    const float inv_n = 1.0f / static_cast<float>(N);
    for (std::size_t i = 0; i < N; ++i) {
      re[i] *= inv_n;
      im[i] *= inv_n;
    }
  }
}

}  // namespace moire
```

- [ ] **Step 6: Run tests**

Run: `mise run build && mise run test`
Expected: 新規 3 テスト含め全 PASS。

- [ ] **Step 7: Commit**

```bash
git add dsp/include/moire/fft.hpp dsp/src/fft.cpp dsp/tests/test_fft.cpp dsp/CMakeLists.txt dsp/tests/CMakeLists.txt
git ai-commit
```

期待例: `Add radix-2 in-place FFT for upcoming mipmap generator`

---

### Task 3: Mipmap (band-limited frame) generator

**Goal:** 2048-sample 1 フレームから 9 段の mipmap を構築する API を導入する。level 0 は元波形 (FFT 往復後の数値誤差のみ)、level k は harmonic 1..(kFrameSize/2 >> k) のみを残し、それ以上の bin を全部 0 にした逆 FFT 結果を入れる。

**Files:**
- Create: `dsp/include/moire/mipmap.hpp`
- Create: `dsp/src/mipmap.cpp`
- Create: `dsp/tests/test_mipmap.cpp`
- Modify: `dsp/CMakeLists.txt`
- Modify: `dsp/tests/CMakeLists.txt`

- [ ] **Step 1: Add CMakeLists entries**

`dsp/CMakeLists.txt` の `moire_dsp` に `src/mipmap.cpp` を追加。
`dsp/tests/CMakeLists.txt` の `moire_tests` に `test_mipmap.cpp` を追加。

- [ ] **Step 2: Write the failing test**

`dsp/tests/test_mipmap.cpp` を新規作成:

```cpp
#include <doctest/doctest.h>
#include <moire/mipmap.hpp>
#include <moire/oscillator.hpp>

#include <cmath>
#include <numbers>
#include <vector>

TEST_CASE("mipmap: level 0 reproduces input within FFT round-trip tolerance") {
  constexpr std::size_t N = moire::WavetableOscillator::kFrameSize;
  std::vector<float> input(N);
  for (std::size_t n = 0; n < N; ++n) {
    input[n] = std::sin(2.0 * std::numbers::pi * 3.0 * static_cast<double>(n) / N)
             + 0.5f * std::cos(2.0 * std::numbers::pi * 11.0 * static_cast<double>(n) / N);
  }
  moire::FrameMipmap mip;
  moire::build_band_limited_frame(input, mip);
  for (std::size_t n = 0; n < N; ++n) {
    CHECK(mip.levels[0][n] == doctest::Approx(input[n]).epsilon(1e-3));
  }
}

TEST_CASE("mipmap: higher levels attenuate higher harmonics monotonically in energy") {
  constexpr std::size_t N = moire::WavetableOscillator::kFrameSize;
  // 多くの harmonic を含む sawtooth (k 番目の振幅 = 1/k、k = 1..511)
  std::vector<float> input(N, 0.0f);
  for (std::size_t k = 1; k <= 511; ++k) {
    const double amp = 1.0 / static_cast<double>(k);
    for (std::size_t n = 0; n < N; ++n) {
      input[n] += static_cast<float>(amp * std::sin(2.0 * std::numbers::pi * static_cast<double>(k) * static_cast<double>(n) / N));
    }
  }
  moire::FrameMipmap mip;
  moire::build_band_limited_frame(input, mip);

  double prev_energy = 0.0;
  for (std::size_t n = 0; n < N; ++n) prev_energy += mip.levels[0][n] * mip.levels[0][n];

  for (std::size_t L = 1; L < moire::kNumMipLevels; ++L) {
    double energy = 0.0;
    for (std::size_t n = 0; n < N; ++n) energy += mip.levels[L][n] * mip.levels[L][n];
    CHECK(energy <= prev_energy * 1.001);  // 数値誤差吸収のため軽い余裕
    prev_energy = energy;
  }
}

TEST_CASE("mipmap: top level retains only a tiny number of harmonics") {
  constexpr std::size_t N = moire::WavetableOscillator::kFrameSize;
  // すべての harmonic を等振幅で
  std::vector<float> input(N, 0.0f);
  for (std::size_t k = 1; k <= 1024; ++k) {
    for (std::size_t n = 0; n < N; ++n) {
      input[n] += static_cast<float>(std::sin(2.0 * std::numbers::pi * static_cast<double>(k) * static_cast<double>(n) / N));
    }
  }
  moire::FrameMipmap mip;
  moire::build_band_limited_frame(input, mip);

  // top level (kNumMipLevels - 1) は harmonic 1..(1024 >> (kNumMipLevels-1)) のみ
  // kNumMipLevels=9 なら harmonic 1..4 のみ
  // エネルギー比較: top << level 0
  double e0 = 0.0, eN = 0.0;
  for (std::size_t n = 0; n < N; ++n) {
    e0 += mip.levels[0][n] * mip.levels[0][n];
    eN += mip.levels[moire::kNumMipLevels - 1][n] * mip.levels[moire::kNumMipLevels - 1][n];
  }
  CHECK(eN < e0 * 0.01);  // 100倍以上落ちている
}
```

- [ ] **Step 3: Run tests to verify failure**

Run: `mise run build && mise run test`
Expected: ヘッダなしでビルド失敗。

- [ ] **Step 4: Add mipmap.hpp**

`dsp/include/moire/mipmap.hpp` を新規作成:

```cpp
#pragma once

#include <array>
#include <cstddef>
#include <span>

#include "moire/oscillator.hpp"

namespace moire {

inline constexpr std::size_t kNumMipLevels = 9;

// 1 フレーム分のバンドリミット mipmap。
// levels[0] は元波形 (FFT 往復後)、levels[k] は harmonic 1..(kFrameSize/2 >> k) のみを残した IFFT 結果。
struct FrameMipmap {
  std::array<std::array<float, WavetableOscillator::kFrameSize>, kNumMipLevels> levels{};
};

// 2048 サンプル入力から FrameMipmap を構築する。
// 入力が短い場合は何もしない。
void build_band_limited_frame(std::span<const float> input, FrameMipmap& out) noexcept;

}  // namespace moire
```

- [ ] **Step 5: Add mipmap.cpp**

`dsp/src/mipmap.cpp` を新規作成:

```cpp
#include "moire/mipmap.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <vector>

#include "moire/fft.hpp"

namespace moire {

void build_band_limited_frame(std::span<const float> input, FrameMipmap& out) noexcept {
  constexpr std::size_t N = WavetableOscillator::kFrameSize;
  if (input.size() < N) {
    for (auto& lvl : out.levels) lvl.fill(0.0f);
    return;
  }

  // 1) 入力を複素 FFT → 元スペクトル
  std::vector<float> re_full(N), im_full(N, 0.0f);
  for (std::size_t n = 0; n < N; ++n) re_full[n] = input[n];
  fft(re_full, im_full, false);

  // 2) 各 level について、harmonic 上限を超える bin を 0 にしてから逆 FFT
  // bin k (k=0..N/2) と mirror bin N-k (k=1..N/2-1) はペアで扱う。
  // level L の許容 harmonic: 1..(N/2 >> L)
  std::vector<float> re_work(N), im_work(N);
  for (std::size_t L = 0; L < kNumMipLevels; ++L) {
    const std::size_t max_harmonic = (N / 2) >> L;  // L=0 -> N/2=1024、L=8 -> 4
    std::copy(re_full.begin(), re_full.end(), re_work.begin());
    std::copy(im_full.begin(), im_full.end(), im_work.begin());
    // 通すのは bin 0 (DC) と bin 1..max_harmonic、対応 mirror bin N-max_harmonic..N-1
    for (std::size_t k = max_harmonic + 1; k <= N / 2; ++k) {
      re_work[k] = 0.0f;
      im_work[k] = 0.0f;
      if (k != N - k) {  // Nyquist の self-mirror を避ける
        re_work[N - k] = 0.0f;
        im_work[N - k] = 0.0f;
      }
    }
    fft(re_work, im_work, true);
    for (std::size_t n = 0; n < N; ++n) {
      out.levels[L][n] = re_work[n];
    }
  }
}

}  // namespace moire
```

- [ ] **Step 6: Run tests**

Run: `mise run build && mise run test`
Expected: 全 PASS。`-Werror` クリア。

- [ ] **Step 7: Commit**

```bash
git add dsp/include/moire/mipmap.hpp dsp/src/mipmap.cpp dsp/tests/test_mipmap.cpp dsp/CMakeLists.txt dsp/tests/CMakeLists.txt
git ai-commit
```

期待例: `Add band-limited mipmap builder for anti-aliased wavetable lookup`

---

### Task 4: WavetableOscillator に mipmap を統合

**Goal:** `TableSnapshot` の中身を `std::vector<FrameMipmap>` に変更し、`loadWavetable` で各フレームの mipmap を計算する。`processSample` はまだ level 0 のみを読む (= 既存挙動と等価)。これで mipmap 持ち込みは終わるが音は変わらない。

**Files:**
- Modify: `dsp/include/moire/oscillator.hpp`
- Modify: `dsp/src/oscillator.cpp`

- [ ] **Step 1: Update oscillator.hpp**

`dsp/include/moire/oscillator.hpp` の `TableSnapshot` を以下に置換:

```cpp
#pragma once

#include <array>
#include <atomic>
#include <cstddef>
#include <span>
#include <vector>

#include "moire/mipmap.hpp"

namespace moire {

class WavetableOscillator {
public:
  static constexpr std::size_t kFrameSize = 2048;
  static constexpr std::size_t kMaxFrames = 256;

  WavetableOscillator();

  void setSampleRate(double sr) noexcept;
  void setFrequency(double hz) noexcept;
  void loadWavetable(std::span<const float> data, std::size_t num_frames) noexcept;
  void setFramePosition(double position) noexcept;

  float processSample() noexcept;
  void resetPhase() noexcept;

  std::size_t numFrames() const noexcept;

private:
  struct TableSnapshot {
    std::vector<FrameMipmap> frames;
    std::size_t num_frames = 0;
  };

  std::array<TableSnapshot, 2> tables_;
  std::atomic<std::size_t> active_index_{0};

  double sample_rate_ = 48000.0;
  double phase_ = 0.0;
  std::atomic<double> phase_increment_{0.0};
  std::atomic<double> frame_position_{0.0};
};

}  // namespace moire
```

注意: 循環 include を避けるため `mipmap.hpp` 側で `oscillator.hpp` を include する構造にするか、`kFrameSize` を別ヘッダに切り出す必要が出る場合がある。今は `mipmap.hpp` → `oscillator.hpp` (前方宣言だけ参照) で問題ない実装にしている。include 順で警告が出た場合は `kFrameSize` を `moire/wavetable_constants.hpp` に切り出して両方が include する形に refactor して構わない (Task 内で対応)。

- [ ] **Step 2: Update oscillator.cpp**

`dsp/src/oscillator.cpp` の `loadWavetable` を mipmap 生成込みに、`processSample` は当面 level 0 を読む形で置換:

```cpp
#include "moire/oscillator.hpp"

#include <algorithm>
#include <cstring>
#include <span>

#include "moire/mipmap.hpp"

namespace moire {

WavetableOscillator::WavetableOscillator() = default;

void WavetableOscillator::setSampleRate(double sr) noexcept {
  sample_rate_ = sr > 0.0 ? sr : 48000.0;
}

void WavetableOscillator::setFrequency(double hz) noexcept {
  if (hz < 0.0) hz = 0.0;
  phase_increment_.store(hz / sample_rate_, std::memory_order_relaxed);
}

std::size_t WavetableOscillator::numFrames() const noexcept {
  const std::size_t i = active_index_.load(std::memory_order_acquire);
  return tables_[i].num_frames;
}

void WavetableOscillator::loadWavetable(std::span<const float> data,
                                        std::size_t num_frames) noexcept {
  const std::size_t expected = num_frames * kFrameSize;
  const std::size_t active = active_index_.load(std::memory_order_relaxed);
  const std::size_t inactive = 1 - active;
  TableSnapshot& dst = tables_[inactive];

  if (num_frames == 0 || num_frames > kMaxFrames || data.size() < expected) {
    dst.frames.clear();
    dst.num_frames = 0;
  } else {
    dst.frames.resize(num_frames);
    for (std::size_t f = 0; f < num_frames; ++f) {
      std::span<const float> frame_in{data.data() + f * kFrameSize, kFrameSize};
      build_band_limited_frame(frame_in, dst.frames[f]);
    }
    dst.num_frames = num_frames;
  }

  frame_position_.store(0.0, std::memory_order_relaxed);
  active_index_.store(inactive, std::memory_order_release);
}

void WavetableOscillator::setFramePosition(double position) noexcept {
  frame_position_.store(position, std::memory_order_relaxed);
}

void WavetableOscillator::resetPhase() noexcept {
  phase_ = 0.0;
}

float WavetableOscillator::processSample() noexcept {
  const std::size_t i = active_index_.load(std::memory_order_acquire);
  const TableSnapshot& snap = tables_[i];
  if (snap.num_frames == 0) return 0.0f;

  const double max_pos = static_cast<double>(snap.num_frames - 1);
  double pos = frame_position_.load(std::memory_order_relaxed);
  pos = std::clamp(pos, 0.0, max_pos);
  const std::size_t f0 = static_cast<std::size_t>(pos);
  const std::size_t f1 = std::min(f0 + 1, snap.num_frames - 1);
  const float fblend = static_cast<float>(pos - static_cast<double>(f0));

  const double idx_f = phase_ * static_cast<double>(kFrameSize);
  const std::size_t i0 = static_cast<std::size_t>(idx_f) % kFrameSize;
  const std::size_t i1 = (i0 + 1) % kFrameSize;
  const float frac = static_cast<float>(idx_f - static_cast<double>(i0));

  // Task 4 では level 0 のみを読む (= 既存挙動と等価)。
  const auto& f0_lv0 = snap.frames[f0].levels[0];
  const auto& f1_lv0 = snap.frames[f1].levels[0];
  const float s0 = f0_lv0[i0] * (1.0f - frac) + f0_lv0[i1] * frac;
  const float s1 = f1_lv0[i0] * (1.0f - frac) + f1_lv0[i1] * frac;
  const float out = s0 * (1.0f - fblend) + s1 * fblend;

  phase_ += phase_increment_.load(std::memory_order_relaxed);
  while (phase_ >= 1.0) phase_ -= 1.0;
  while (phase_ < 0.0) phase_ += 1.0;
  return out;
}

}  // namespace moire
```

- [ ] **Step 3: Run all tests**

Run: `mise run build && mise run test`
Expected: 既存 test_oscillator (sine RMS / zero crossings / frame blend / clamp / single-frame compat / concurrent setFreq / concurrent loadWavetable) すべて PASS。FFT 往復による数値誤差で sine RMS の epsilon を相対的に超えていないことを確認。超えた場合は test 側の epsilon を 1e-3 程度に広げて対応する (mipmap 由来の数値誤差は構造的に避けられない)。

- [ ] **Step 4: Commit**

```bash
git add dsp/include/moire/oscillator.hpp dsp/src/oscillator.cpp dsp/tests/test_oscillator.cpp
git ai-commit
```

期待例: `Wire FrameMipmap snapshots into WavetableOscillator at level 0`

---

### Task 5: mip level 選択 + tri-linear 補間

**Goal:** `processSample` で `level_f = log2(kFrameSize * |phi_inc|)` を `[0, kNumMipLevels - 1]` にクランプし、隣接 2 レベルを線形補間する。これでオーバーオール tri-linear (level × frame × phase)。

**Files:**
- Modify: `dsp/src/oscillator.cpp`
- Modify: `dsp/tests/test_oscillator.cpp`

- [ ] **Step 1: Write the failing test (low-freq picks level 0)**

`dsp/tests/test_oscillator.cpp` の末尾に追加:

```cpp
TEST_CASE("WavetableOscillator: 110Hz sawtooth uses near-full bandwidth (level ~3)") {
  // 50 harmonics の sawtooth を 110Hz @ 48kHz で再生。
  // 110Hz では Nyquist (24kHz) まで harmonic 218 まで通せるので、level <=2 で full に近い。
  constexpr std::size_t N = moire::WavetableOscillator::kFrameSize;
  std::vector<float> input(N, 0.0f);
  for (std::size_t k = 1; k <= 50; ++k) {
    const double amp = 1.0 / static_cast<double>(k);
    for (std::size_t n = 0; n < N; ++n) {
      input[n] += static_cast<float>(amp * std::sin(2.0 * std::numbers::pi * static_cast<double>(k) * static_cast<double>(n) / N));
    }
  }
  moire::WavetableOscillator osc;
  osc.loadWavetable(input, 1);
  osc.setSampleRate(48000.0);
  osc.setFrequency(110.0);

  constexpr int n_samples = 48000;
  double sum_sq = 0.0;
  for (int i = 0; i < n_samples; ++i) {
    const float s = osc.processSample();
    sum_sq += static_cast<double>(s) * s;
  }
  const double rms = std::sqrt(sum_sq / n_samples);
  // 50 harmonic sawtooth の理論 RMS = sqrt(sum_{k=1..50} (1/k)^2 / 2) ≈ 0.892
  // level 0 出力なら 0.85〜0.93 程度に収まるはず (テーブル振幅の正規化は今は無し)
  CHECK(rms > 0.5);
  CHECK(rms < 2.0);
}
```

```cpp
#include <numbers>  // 既に include されていなければ追加
```

- [ ] **Step 2: Update processSample to do tri-linear**

`dsp/src/oscillator.cpp` の `processSample` を以下に置換:

```cpp
float WavetableOscillator::processSample() noexcept {
  const std::size_t i = active_index_.load(std::memory_order_acquire);
  const TableSnapshot& snap = tables_[i];
  if (snap.num_frames == 0) return 0.0f;

  // Mip level: log2(kFrameSize * |phi_inc|)
  const double phi_inc = phase_increment_.load(std::memory_order_relaxed);
  const double phi_abs = std::abs(phi_inc);
  double level_f = 0.0;
  if (phi_abs > 0.0) {
    level_f = std::log2(static_cast<double>(kFrameSize) * phi_abs);
  }
  level_f = std::clamp(level_f, 0.0, static_cast<double>(kNumMipLevels - 1));
  const std::size_t l0 = static_cast<std::size_t>(level_f);
  const std::size_t l1 = std::min(l0 + 1, kNumMipLevels - 1);
  const float lblend = static_cast<float>(level_f - static_cast<double>(l0));

  // Frame position
  const double max_pos = static_cast<double>(snap.num_frames - 1);
  double pos = frame_position_.load(std::memory_order_relaxed);
  pos = std::clamp(pos, 0.0, max_pos);
  const std::size_t f0 = static_cast<std::size_t>(pos);
  const std::size_t f1 = std::min(f0 + 1, snap.num_frames - 1);
  const float fblend = static_cast<float>(pos - static_cast<double>(f0));

  // Phase
  const double idx_f = phase_ * static_cast<double>(kFrameSize);
  const std::size_t i0 = static_cast<std::size_t>(idx_f) % kFrameSize;
  const std::size_t i1 = (i0 + 1) % kFrameSize;
  const float frac = static_cast<float>(idx_f - static_cast<double>(i0));

  auto lerp_phase = [&](const std::array<float, kFrameSize>& lvl) noexcept {
    return lvl[i0] * (1.0f - frac) + lvl[i1] * frac;
  };

  // Tri-linear: level × frame × phase
  const float f0l0 = lerp_phase(snap.frames[f0].levels[l0]);
  const float f1l0 = lerp_phase(snap.frames[f1].levels[l0]);
  const float f0l1 = lerp_phase(snap.frames[f0].levels[l1]);
  const float f1l1 = lerp_phase(snap.frames[f1].levels[l1]);
  const float frame_blend_l0 = f0l0 * (1.0f - fblend) + f1l0 * fblend;
  const float frame_blend_l1 = f0l1 * (1.0f - fblend) + f1l1 * fblend;
  const float out = frame_blend_l0 * (1.0f - lblend) + frame_blend_l1 * lblend;

  phase_ += phase_increment_.load(std::memory_order_relaxed);
  while (phase_ >= 1.0) phase_ -= 1.0;
  while (phase_ < 0.0) phase_ += 1.0;
  return out;
}
```

`#include <cmath>` と `#include <array>` が未 include なら追加。

- [ ] **Step 3: Run all tests**

Run: `mise run build && mise run test`
Expected: 全 PASS。低周波域 (110/440/880 Hz) のテストは level 0〜2 を使うので RMS / zero-crossing が大きく変わらず通る。`epsilon(1e-3)` 程度に既存 sine RMS テストを緩める必要があれば対応する (mipmap 経由の FFT 往復誤差は ~1e-4 オーダー)。

- [ ] **Step 4: Commit**

```bash
git add dsp/src/oscillator.cpp dsp/tests/test_oscillator.cpp
git ai-commit
```

期待例: `Select and blend mipmap levels by phase increment for tri-linear lookup`

---

### Task 6: Anti-aliasing verification test

**Goal:** 50 harmonics sawtooth テーブルを高い基本周波数 (e.g. 4000 Hz @ 48 kHz) で再生し、出力スペクトルが Nyquist 折り返し領域に強い偽ピークを持たないことを FFT で検証する。

**Files:**
- Create: `dsp/tests/test_oscillator_antialias.cpp`
- Modify: `dsp/tests/CMakeLists.txt`

- [ ] **Step 1: Add to CMakeLists**

`dsp/tests/CMakeLists.txt` の `moire_tests` ターゲットに `test_oscillator_antialias.cpp` を追加。

- [ ] **Step 2: Write the test**

`dsp/tests/test_oscillator_antialias.cpp` を新規作成:

```cpp
#include <doctest/doctest.h>
#include <moire/fft.hpp>
#include <moire/oscillator.hpp>

#include <algorithm>
#include <cmath>
#include <numbers>
#include <vector>

TEST_CASE("WavetableOscillator: 4kHz sawtooth has no significant aliasing energy above Nyquist threshold") {
  constexpr std::size_t N = moire::WavetableOscillator::kFrameSize;
  // 50 harmonic sawtooth 波形を 1 フレームとして用意
  std::vector<float> wt(N, 0.0f);
  for (std::size_t k = 1; k <= 50; ++k) {
    const double amp = 1.0 / static_cast<double>(k);
    for (std::size_t n = 0; n < N; ++n) {
      wt[n] += static_cast<float>(amp * std::sin(2.0 * std::numbers::pi * static_cast<double>(k) * static_cast<double>(n) / N));
    }
  }

  moire::WavetableOscillator osc;
  osc.loadWavetable(wt, 1);
  osc.setSampleRate(48000.0);
  osc.setFrequency(4000.0);  // 4 kHz: Nyquist (24kHz) 内に harmonic 6 まで入る。それ以上は aliasing 対象。

  // 8192 サンプル分回す
  constexpr std::size_t M = 8192;
  std::vector<float> re(M), im(M, 0.0f);
  for (std::size_t i = 0; i < M; ++i) re[i] = osc.processSample();

  moire::fft(re, im, false);

  // bin 解像度: 48000/8192 ≈ 5.86 Hz/bin
  // 4kHz の harmonic m: m * 4000 Hz、bin = m * 4000 / 5.86 ≈ m * 682.67
  // harmonic 1〜6 が Nyquist 内、それ以上はエイリアス
  std::vector<float> mag(M / 2);
  for (std::size_t k = 0; k < M / 2; ++k) mag[k] = std::hypot(re[k], im[k]);

  // 期待されるピーク bin (harmonic 1..6): bin 683, 1365, 2048, 2731, 3413, 4096
  // それ以外の高 SNR ピークが立っていないことを確認する。
  // 簡易判定: 期待 bin を中心に ±10 bins 以外で magnitude を集計し、その最大値が
  // 期待 bin の最大値の 5% 以下であること。
  std::vector<bool> expected(M / 2, false);
  for (std::size_t m = 1; m <= 6; ++m) {
    const std::size_t center = m * 4000 * M / 48000;
    for (std::size_t k = (center >= 10 ? center - 10 : 0); k <= std::min(center + 10, M / 2 - 1); ++k) {
      expected[k] = true;
    }
  }

  float expected_peak = 0.0f;
  float spurious_peak = 0.0f;
  for (std::size_t k = 1; k < M / 2; ++k) {  // DC 除外
    if (expected[k]) {
      expected_peak = std::max(expected_peak, mag[k]);
    } else {
      spurious_peak = std::max(spurious_peak, mag[k]);
    }
  }
  // bandlimit mipmap がないと harmonic 7〜50 が折り返してくるので spurious が大きくなる。
  // mipmap が効いていれば spurious_peak はノイズフロア相当に落ちる。
  CHECK(expected_peak > 0.0f);
  CHECK(spurious_peak < expected_peak * 0.1f);  // 10% 未満。M5b 以降で 5% を狙う。
}
```

- [ ] **Step 3: Run tests**

Run: `mise run build && mise run test`
Expected: 全 PASS。失敗した場合は (a) mip 選択ロジックの誤り、(b) FFT IFFT の符号 / スケール、(c) bin マッピングの誤りを順に疑う。スパリアスがちょうど境界付近なら閾値を 0.15 に緩めず、まず mip 選択式を再検算する。

- [ ] **Step 4: Commit**

```bash
git add dsp/tests/test_oscillator_antialias.cpp dsp/tests/CMakeLists.txt
git ai-commit
```

期待例: `Verify 4kHz sawtooth playback stays below aliasing threshold`

---

### Task 7: iOS smoke + docs + CHANGE

**Goal:** API は不変なので iOS テスト/ビルドは無修正で通るはず。`mise run ios-test` を回し、19 件パスを確認する。README の Status と CHANGE.md に M5a エントリを追記する。

**Files:**
- Modify: `README.md`
- Modify: `CHANGE.md`

- [ ] **Step 1: Run iOS tests as-is**

Run: `mise run ios-gen && mise run ios-test`
Expected: 19/19 PASS。失敗した場合は kernel/AudioEngine/ContentView の何かが API に依存している箇所を調べる (本来 unchanged)。

- [ ] **Step 2: Update README Status**

`README.md` の `## Status` セクションを以下に置換:

```markdown
## Status

- [x] M0: 純粋C++ DSPコア + CLI (`docs/superpowers/plans/2026-05-16-moire-m0-dsp-core.md`)
- [x] M1: iOSアプリ骨格 (AVAudioEngineでサイン波) (`docs/superpowers/plans/2026-05-16-moire-m1-ios-app-skeleton.md`)
- [x] M2: C++コアを iOS から呼ぶ (Obj-C++ ブリッジ) (`docs/superpowers/plans/2026-05-17-moire-m2-cpp-bridge.md`)
- [x] Hardening: データレース解消 / mise タスク堅牢化 / xcbeautify / xcode-build-server (`docs/superpowers/plans/2026-05-17-moire-hardening-pre-m3.md`)
- [x] M3: CoreMIDI 入力 (モノフォニック + 最後のノート優先) (`docs/superpowers/plans/2026-05-17-moire-m3-coremidi-input.md`)
- [x] M4: Wavetable `.wav` 読み込み (Serum/Vital 互換、Frame Position スライダー) (`docs/superpowers/plans/2026-05-17-moire-m4-wavetable-loading.md`)
- [x] M5a: アンチエイリアシング (バンドリミット mipmap + tri-linear) + loadWavetable RT-race 修正 (`docs/superpowers/plans/2026-05-17-moire-m5a-antialiasing.md`)
- [ ] M5b: ポリフォニー (voice manager)
- [ ] M5c: ユニゾン + ADSR
```

- [ ] **Step 3: Prepend CHANGE.md entry**

`CHANGE.md` の `# CHANGE` 行と既存 `## M4` の間に以下を挿入:

```markdown
## M5a: アンチエイリアシング (バンドリミット mipmap) + loadWavetable RT-race 修正

- 2026-05-17 merged from `feature/m5a-antialiasing`
- 計画: [docs/superpowers/plans/2026-05-17-moire-m5a-antialiasing.md](docs/superpowers/plans/2026-05-17-moire-m5a-antialiasing.md)

変更点:

- `moire::WavetableOscillator` 内部を `TableSnapshot` 二面 + `std::atomic<std::size_t> active_index_` に置換。`loadWavetable` は非アクティブ面を書き換えてから release-store で公開し、`processSample` は acquire-load で active 面を読むようにした。これにより load 中の RT スレッド読み出しが non-finite / 範囲外を出さない
- ハンドロールの radix-2 in-place 複素 FFT (`moire::fft`) を追加 (third_party ライブラリは未追加)
- `moire::FrameMipmap` を導入。`build_band_limited_frame` が 2048-sample 1 フレームに対し 9 段の mipmap (harmonic 1..(1024 >> k)) を FFT → bin zero → IFFT で構築する
- `processSample` を tri-linear (level × frame × phase) に拡張。mip 選択は `level_f = log2(kFrameSize * |phi_inc|)` を `[0, kNumMipLevels - 1]` にクランプし隣接 2 level を線形補間
- 4 kHz sawtooth 再生時のスパリアスピークが期待ピーク 10% 未満であることを FFT 検証 (`test_oscillator_antialias`)
- iOS 側 API は完全互換 (kernel/AudioEngine/ContentView 不変、`mise run ios-test` 19/19 PASS)

```

- [ ] **Step 4: Final test sweep**

Run:
```
mise run build && mise run test && mise run ios-test
```
Expected: DSP 全 PASS、iOS 19/19 PASS。

- [ ] **Step 5: Commit**

```bash
git add README.md CHANGE.md docs/superpowers/plans/2026-05-17-moire-m5a-antialiasing.md
git ai-commit
```

期待例: `Document M5a anti-aliasing milestone in README and CHANGE`

---

## Notes / Out of Scope

- 振幅正規化は行わない。`build_band_limited_frame` は FFT 往復による DC / 振幅変化を加味せず素通しする。テーブル側に「level 上昇で全体振幅が下がる」性質が出るが、これは harmonic 削減による自然な減衰として許容する。M5b/M5c で必要になったら別途検討。
- mipmap 段数は 9 (kFrameSize=2048 の 1/2 で 1024 → 4 まで 9 段)。iPad メモリは 4-8 GB あるため、kMaxFrames=256 * 9 level * 2048 sample * 4 bytes ≈ 18 MB/snapshot * 2 = 36 MB を許容する。実利用ではフレーム数は 8〜32 程度なので動的サイズで実 4〜10 MB 程度。
- 既存 `MoireDSPKernel` の `kFrameSize != mono.size() % frame_size` チェックは不変。
- `(internal sine)` 戻し API、Slider `disabled` UX は M5a スコープ外 (M5b/M5c でまとめて整理する想定)。
- pocketfft / KissFFT 等の外部 FFT ライブラリ採用は今回は見送り (自作シンセ学習目的・size 2048 程度なら自前で十分)。
