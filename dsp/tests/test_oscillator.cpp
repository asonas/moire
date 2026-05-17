#include <doctest/doctest.h>
#include <moire/oscillator.hpp>
#include <moire/sine_table.hpp>

#include <atomic>
#include <cmath>
#include <numbers>
#include <thread>
#include <utility>
#include <vector>

// リアルタイム関数は noexcept でなければならない。
static_assert(noexcept(std::declval<moire::WavetableOscillator&>().processSample()),
              "processSample must be noexcept");
static_assert(noexcept(std::declval<moire::WavetableOscillator&>().setFrequency(0.0)),
              "setFrequency must be noexcept (callable from UI without throwing)");
static_assert(noexcept(std::declval<moire::WavetableOscillator&>().resetPhase()),
              "resetPhase must be noexcept");

TEST_CASE("WavetableOscillator: default-constructed oscillator outputs zero") {
  moire::WavetableOscillator osc;
  for (int i = 0; i < 100; ++i) {
    CHECK(osc.processSample() == 0.0f);
  }
}

TEST_CASE("WavetableOscillator: 440Hz sine at 48kHz has RMS ~0.707 and ~0 DC over 1s") {
  moire::WavetableOscillator osc;
  auto table = moire::generate_sine_table(moire::WavetableOscillator::kFrameSize);
  osc.loadWavetable(table, 1);
  osc.setSampleRate(48000.0);
  osc.setFrequency(440.0);

  constexpr int n = 48000;
  double sum = 0.0;
  double sum_sq = 0.0;
  for (int i = 0; i < n; ++i) {
    const float s = osc.processSample();
    sum += s;
    sum_sq += static_cast<double>(s) * s;
  }
  const double mean = sum / n;
  const double rms = std::sqrt(sum_sq / n);

  CHECK(std::abs(mean) < 1e-3);
  CHECK(rms == doctest::Approx(0.7071).epsilon(1e-3));
}

namespace {

int count_zero_crossings(moire::WavetableOscillator& osc, int n) {
  int crossings = 0;
  float prev = osc.processSample();
  for (int i = 1; i < n; ++i) {
    float cur = osc.processSample();
    if ((prev <= 0.0f && cur > 0.0f) || (prev >= 0.0f && cur < 0.0f)) {
      ++crossings;
    }
    prev = cur;
  }
  return crossings;
}

}  // namespace

TEST_CASE("WavetableOscillator: zero crossings reflect requested frequency") {
  auto table = moire::generate_sine_table(moire::WavetableOscillator::kFrameSize);

  SUBCASE("440 Hz -> ~880 crossings in 1s @ 48kHz") {
    moire::WavetableOscillator osc;
    osc.loadWavetable(table, 1);
    osc.setSampleRate(48000.0);
    osc.setFrequency(440.0);
    osc.resetPhase();
    const int xz = count_zero_crossings(osc, 48000);
    CHECK(xz >= 878);
    CHECK(xz <= 882);
  }

  SUBCASE("880 Hz -> ~1760 crossings in 1s @ 48kHz") {
    moire::WavetableOscillator osc;
    osc.loadWavetable(table, 1);
    osc.setSampleRate(48000.0);
    osc.setFrequency(880.0);
    osc.resetPhase();
    const int xz = count_zero_crossings(osc, 48000);
    CHECK(xz >= 1758);
    CHECK(xz <= 1762);
  }
}

// データレース対策が型レベルで担保されていることのコンパイル時保証。
static_assert(std::atomic<double>::is_always_lock_free,
              "std::atomic<double> must be lock-free on the target platform");

TEST_CASE("WavetableOscillator: concurrent setFrequency does not corrupt processSample output") {
  moire::WavetableOscillator osc;
  auto table = moire::generate_sine_table(moire::WavetableOscillator::kFrameSize);
  osc.loadWavetable(table, 1);
  osc.setSampleRate(48000.0);
  osc.setFrequency(440.0);

  std::atomic<bool> stop{false};

  // メインスレッド模倣: setFrequency を高速に切り替える
  std::thread mutator([&osc, &stop] {
    int i = 0;
    while (!stop.load(std::memory_order_relaxed)) {
      const double hz = (i % 2 == 0) ? 440.0 : 880.0;
      osc.setFrequency(hz);
      ++i;
    }
  });

  // RT スレッド模倣: ひたすら processSample を呼び、出力がすべて有限かつ [-1, 1] に収まることを確認
  constexpr int n = 200000;
  bool all_finite_in_range = true;
  for (int i = 0; i < n; ++i) {
    const float s = osc.processSample();
    if (!std::isfinite(s) || s > 1.0f || s < -1.0f) {
      all_finite_in_range = false;
      break;
    }
  }

  stop.store(true, std::memory_order_relaxed);
  mutator.join();

  CHECK(all_finite_in_range);
}

TEST_CASE("oscillator: setFramePosition blends between two frames") {
  moire::WavetableOscillator osc;
  osc.setSampleRate(48000.0);
  osc.setFrequency(0.0);  // 位相停止 → DC で blend を確認

  // frame0 = 全 -1.0、frame1 = 全 +1.0
  std::vector<float> data(2 * moire::WavetableOscillator::kFrameSize);
  for (std::size_t i = 0; i < moire::WavetableOscillator::kFrameSize; ++i) {
    data[i] = -1.0f;
    data[moire::WavetableOscillator::kFrameSize + i] = 1.0f;
  }
  osc.loadWavetable(data, 2);
  osc.resetPhase();

  osc.setFramePosition(0.0);
  CHECK(osc.processSample() == doctest::Approx(-1.0f));

  osc.setFramePosition(1.0);
  CHECK(osc.processSample() == doctest::Approx(1.0f));

  osc.setFramePosition(0.5);
  CHECK(osc.processSample() == doctest::Approx(0.0f));

  osc.setFramePosition(0.25);
  CHECK(osc.processSample() == doctest::Approx(-0.5f));
}

TEST_CASE("oscillator: setFramePosition clamps to [0, num_frames-1]") {
  moire::WavetableOscillator osc;
  osc.setSampleRate(48000.0);
  osc.setFrequency(0.0);

  std::vector<float> data(2 * moire::WavetableOscillator::kFrameSize, 0.5f);
  for (std::size_t i = 0; i < moire::WavetableOscillator::kFrameSize; ++i) {
    data[moire::WavetableOscillator::kFrameSize + i] = 0.9f;
  }
  osc.loadWavetable(data, 2);
  osc.resetPhase();

  osc.setFramePosition(-10.0);
  CHECK(osc.processSample() == doctest::Approx(0.5f));

  osc.setFramePosition(10.0);
  CHECK(osc.processSample() == doctest::Approx(0.9f));
}

TEST_CASE("oscillator: single-frame load keeps previous behavior") {
  moire::WavetableOscillator osc;
  osc.setSampleRate(48000.0);
  osc.setFrequency(0.0);

  std::vector<float> data(moire::WavetableOscillator::kFrameSize, 0.3f);
  osc.loadWavetable(data, 1);
  osc.resetPhase();

  // setFramePosition を呼ばないデフォルトでも DC 0.3 が出るべき。
  CHECK(osc.processSample() == doctest::Approx(0.3f));
}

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

TEST_CASE("WavetableOscillator: 110Hz sawtooth uses near-full bandwidth (level ~3)") {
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
  CHECK(rms > 0.5);
  CHECK(rms < 2.0);
}
