#include <doctest/doctest.h>
#include "moire/lfo.hpp"

#include <algorithm>
#include <cmath>
#include <vector>

TEST_CASE("LFO defaults") {
  moire::LFO lfo;
  CHECK(lfo.rateHz() == doctest::Approx(1.0));
  CHECK(lfo.waveform() == moire::LFO::Waveform::Sine);
}

TEST_CASE("LFO clamps rate") {
  moire::LFO lfo;
  lfo.setRateHz(0.0);
  CHECK(lfo.rateHz() == doctest::Approx(0.01));
  lfo.setRateHz(100.0);
  CHECK(lfo.rateHz() == doctest::Approx(30.0));
}

namespace {
constexpr double kSampleRate = 48000.0;

std::vector<float> render(moire::LFO& lfo, std::size_t n) {
  std::vector<float> out(n);
  for (std::size_t i = 0; i < n; ++i) out[i] = lfo.tick();
  return out;
}
}  // namespace

TEST_CASE("LFO Sine produces bipolar smooth wave") {
  moire::LFO lfo;
  lfo.setSampleRate(kSampleRate);
  lfo.setRateHz(10.0);
  lfo.setWaveform(moire::LFO::Waveform::Sine);

  auto out = render(lfo, 4800);
  float min_v = 1.0f, max_v = -1.0f;
  for (float s : out) { min_v = std::min(min_v, s); max_v = std::max(max_v, s); }
  CHECK(min_v < -0.95f);
  CHECK(max_v > 0.95f);
  CHECK(min_v > -1.01f);
  CHECK(max_v < 1.01f);
}

TEST_CASE("LFO Triangle has linear ramps") {
  moire::LFO lfo;
  lfo.setSampleRate(kSampleRate);
  lfo.setRateHz(1.0);
  lfo.setWaveform(moire::LFO::Waveform::Triangle);

  auto out = render(lfo, 48000);
  float min_v = 1.0f, max_v = -1.0f;
  for (float s : out) { min_v = std::min(min_v, s); max_v = std::max(max_v, s); }
  CHECK(min_v < -0.95f);
  CHECK(max_v > 0.95f);
}

TEST_CASE("LFO Square alternates between -1 and +1") {
  moire::LFO lfo;
  lfo.setSampleRate(kSampleRate);
  lfo.setRateHz(1.0);
  lfo.setWaveform(moire::LFO::Waveform::Square);

  auto out = render(lfo, 48000);
  int pos = 0, neg = 0;
  for (float s : out) {
    if (s > 0.9f) ++pos;
    else if (s < -0.9f) ++neg;
  }
  CHECK(pos > 20000);
  CHECK(neg > 20000);
}

TEST_CASE("LFO Saw ramps from -1 to +1 then drops") {
  moire::LFO lfo;
  lfo.setSampleRate(kSampleRate);
  lfo.setRateHz(1.0);
  lfo.setWaveform(moire::LFO::Waveform::Saw);

  auto out = render(lfo, 48000);
  float min_v = 1.0f, max_v = -1.0f;
  for (float s : out) { min_v = std::min(min_v, s); max_v = std::max(max_v, s); }
  CHECK(min_v < -0.95f);
  CHECK(max_v > 0.95f);
}

TEST_CASE("LFO reset returns phase to zero") {
  moire::LFO lfo;
  lfo.setSampleRate(kSampleRate);
  lfo.setRateHz(1.0);
  lfo.setWaveform(moire::LFO::Waveform::Sine);
  lfo.tick(); lfo.tick();
  lfo.reset();
  const float first = lfo.tick();
  CHECK(std::abs(first) < 0.001f);
}

TEST_CASE("LFO Custom rising-ramp curve increases monotonically over a cycle") {
  moire::LFO lfo;
  lfo.setSampleRate(256.0);
  lfo.setRateHz(1.0);  // 1 cycle = 256 samples
  const float xs[] = {0.0f, 1.0f};
  const float ys[] = {0.0f, 1.0f};
  lfo.setCustomCurve(xs, ys, 2);
  lfo.setWaveform(moire::LFO::Waveform::Custom);
  lfo.reset();
  std::vector<float> out;
  for (int i = 0; i < 256; ++i) out.push_back(lfo.tick());
  CHECK(out.front() == doctest::Approx(-1.0f).epsilon(0.02f));
  CHECK(out[128] == doctest::Approx(0.0f).epsilon(0.02f));
  CHECK(out[200] > out[50]);
}

TEST_CASE("LFO Custom curve swap is reflected via double buffer") {
  moire::LFO lfo;
  lfo.setSampleRate(256.0);
  lfo.setRateHz(1.0);
  lfo.setWaveform(moire::LFO::Waveform::Custom);
  const float rising_x[] = {0.0f, 1.0f};
  const float rising_y[] = {0.0f, 1.0f};
  lfo.setCustomCurve(rising_x, rising_y, 2);
  lfo.reset();
  const float rising_at0 = lfo.tick();  // y=0 → -1
  const float falling_x[] = {0.0f, 1.0f};
  const float falling_y[] = {1.0f, 0.0f};
  lfo.setCustomCurve(falling_x, falling_y, 2);
  lfo.reset();
  const float falling_at0 = lfo.tick();  // y=1 → +1
  CHECK(rising_at0 == doctest::Approx(-1.0f).epsilon(0.02f));
  CHECK(falling_at0 == doctest::Approx(1.0f).epsilon(0.02f));
}

TEST_CASE("LFO loopback disabled matches legacy wrap") {
  auto run = [](bool callSetLoopbackFalse) {
    moire::LFO a;
    a.setSampleRate(kSampleRate);
    a.setRateHz(7.0);
    a.setWaveform(moire::LFO::Waveform::Saw);
    if (callSetLoopbackFalse) a.setLoopback(false, 0.0, 1.0);
    return render(a, 4800);
  };
  const auto legacy = run(false);
  const auto withCall = run(true);
  for (std::size_t i = 0; i < legacy.size(); ++i) {
    CHECK(withCall[i] == doctest::Approx(legacy[i]));
  }
}

TEST_CASE("LFO retrigger resets phase on next tick") {
  moire::LFO lfo;
  lfo.setSampleRate(kSampleRate);
  lfo.setRateHz(7.0);
  lfo.setWaveform(moire::LFO::Waveform::Saw);  // 位相に線形 (2*phase-1)
  render(lfo, 1234);  // 位相を進める
  lfo.retrigger();
  const float first = lfo.tick();  // 位相 0 → Saw = -1
  CHECK(first == doctest::Approx(-1.0f).epsilon(0.001));
}

TEST_CASE("LFO loopback keeps phase within loop region after intro") {
  moire::LFO lfo;
  lfo.setSampleRate(kSampleRate);
  lfo.setRateHz(1.0);
  lfo.setWaveform(moire::LFO::Waveform::Saw);
  lfo.setLoopback(true, 0.5, 0.75);  // intro 0->0.75 を一度、以降 [0.5,0.75]
  lfo.retrigger();
  // intro を十分に通過するまで進める (rate 1Hz, 48k sr → 0.75 周到達まで 36000 サンプル)
  render(lfo, 40000);
  // 以降は phase ∈ [0.5, 0.75) に留まる → Saw 出力 ∈ [0.0, 0.5)
  auto out = render(lfo, 4800);
  for (float s : out) {
    const float phase = (s + 1.0f) * 0.5f;
    CHECK(phase >= 0.5f - 0.01f);
    CHECK(phase < 0.75f + 0.01f);
  }
}

TEST_CASE("LFO loopback plays intro once then loops") {
  moire::LFO lfo;
  lfo.setSampleRate(kSampleRate);
  lfo.setRateHz(1.0);
  lfo.setWaveform(moire::LFO::Waveform::Saw);
  lfo.setLoopback(true, 0.5, 0.75);
  lfo.retrigger();
  // 最初の数百サンプルは intro (phase < 0.5) に居る → Saw 出力 < 0
  const float early = lfo.tick();
  CHECK(early < 0.0f);  // phase ~0 → -1 付近
}

TEST_CASE("LFO loopback with start>=end falls back to full wrap") {
  moire::LFO lfo;
  lfo.setSampleRate(kSampleRate);
  lfo.setRateHz(7.0);
  lfo.setWaveform(moire::LFO::Waveform::Saw);
  lfo.setLoopback(true, 0.8, 0.2);  // span <= 0
  auto out = render(lfo, 14000);  // 7Hz/48k: ~2 周分。全域を走査するのに十分
  float min_v = 1.0f, max_v = -1.0f;
  for (float s : out) { min_v = std::min(min_v, s); max_v = std::max(max_v, s); }
  CHECK(min_v < -0.8f);  // 全域を走査している
  CHECK(max_v > 0.8f);
}
