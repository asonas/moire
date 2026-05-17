#include <doctest/doctest.h>
#include <moire/sine_table.hpp>
#include <moire/synth.hpp>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <thread>
#include <vector>

TEST_CASE("Synth: default has no active voice and outputs silence") {
  moire::Synth synth;
  synth.setSampleRate(48000.0);
  CHECK(synth.activeVoiceCount() == 0);
  std::vector<float> buf(256, 1.0f);
  synth.renderFrames(256, buf.data());
  for (float s : buf) CHECK(s == 0.0f);
}

TEST_CASE("Synth: noteOn produces non-zero output once a wavetable is loaded") {
  moire::Synth synth;
  synth.setSampleRate(48000.0);
  auto sine = moire::generate_sine_table(moire::kFrameSize);
  synth.loadWavetable(sine, 1);
  synth.noteOn(69, 100);  // A4 = 440 Hz
  CHECK(synth.activeVoiceCount() == 1);

  std::vector<float> buf(1024, 0.0f);
  synth.renderFrames(1024, buf.data());
  double sum_sq = 0.0;
  for (float s : buf) sum_sq += static_cast<double>(s) * s;
  CHECK(sum_sq > 0.0);
}

TEST_CASE("Synth: noteOff stops the corresponding voice") {
  moire::Synth synth;
  synth.setSampleRate(48000.0);
  auto sine = moire::generate_sine_table(moire::kFrameSize);
  synth.loadWavetable(sine, 1);
  synth.noteOn(69, 100);
  synth.noteOff(69);
  CHECK(synth.activeVoiceCount() == 0);

  std::vector<float> buf(256, 1.0f);
  synth.renderFrames(256, buf.data());
  for (float s : buf) CHECK(s == 0.0f);
}

TEST_CASE("Synth: polyphonic multi-note playback sums voices") {
  moire::Synth synth;
  synth.setSampleRate(48000.0);
  auto sine = moire::generate_sine_table(moire::kFrameSize);
  synth.loadWavetable(sine, 1);

  // C major triad
  synth.noteOn(60, 100);
  synth.noteOn(64, 100);
  synth.noteOn(67, 100);
  CHECK(synth.activeVoiceCount() == 3);

  std::vector<float> buf(2048, 0.0f);
  synth.renderFrames(2048, buf.data());
  // 単音のときより和音のほうがピーク振幅が大きい (ほとんどの位相で和)
  float peak = 0.0f;
  for (float s : buf) peak = std::max(peak, std::abs(s));
  CHECK(peak > 1.0f);  // 単音 sine は ±1、3 音和なら 1 を超える瞬間が必ずある
}

TEST_CASE("Synth: 9th note steals the oldest voice") {
  moire::Synth synth;
  synth.setSampleRate(48000.0);
  auto sine = moire::generate_sine_table(moire::kFrameSize);
  synth.loadWavetable(sine, 1);

  for (int midi = 60; midi < 60 + 8; ++midi) synth.noteOn(midi, 100);
  CHECK(synth.activeVoiceCount() == 8);

  synth.noteOn(80, 100);  // 9 個目: 最古 (midi=60) が盗まれる
  CHECK(synth.activeVoiceCount() == 8);

  // 最古ノート 60 の noteOff は何もしない (もう active でない)
  synth.noteOff(60);
  CHECK(synth.activeVoiceCount() == 8);
  // 80 の noteOff で voice が 1 つ消える
  synth.noteOff(80);
  CHECK(synth.activeVoiceCount() == 7);
}

TEST_CASE("Synth: same-note retrigger reuses the existing voice") {
  moire::Synth synth;
  synth.setSampleRate(48000.0);
  auto sine = moire::generate_sine_table(moire::kFrameSize);
  synth.loadWavetable(sine, 1);

  synth.noteOn(60, 100);
  CHECK(synth.activeVoiceCount() == 1);
  synth.noteOn(60, 120);  // 再トリガ
  CHECK(synth.activeVoiceCount() == 1);

  synth.noteOff(60);
  CHECK(synth.activeVoiceCount() == 0);
}

TEST_CASE("Synth: allNotesOff silences all voices") {
  moire::Synth synth;
  synth.setSampleRate(48000.0);
  auto sine = moire::generate_sine_table(moire::kFrameSize);
  synth.loadWavetable(sine, 1);

  for (int midi = 60; midi < 60 + 5; ++midi) synth.noteOn(midi, 100);
  CHECK(synth.activeVoiceCount() == 5);
  synth.allNotesOff();
  CHECK(synth.activeVoiceCount() == 0);

  std::vector<float> buf(256, 1.0f);
  synth.renderFrames(256, buf.data());
  for (float s : buf) CHECK(s == 0.0f);
}

TEST_CASE("Synth: loadWavetable propagates to all voices via shared store") {
  moire::Synth synth;
  synth.setSampleRate(48000.0);
  // 最初は空テーブル -> 鳴らしても無音
  synth.noteOn(60, 100);
  std::vector<float> buf(256, 1.0f);
  synth.renderFrames(256, buf.data());
  for (float s : buf) CHECK(s == 0.0f);

  // wavetable load 後は鳴る
  auto sine = moire::generate_sine_table(moire::kFrameSize);
  synth.loadWavetable(sine, 1);
  for (float& s : buf) s = 0.0f;
  synth.renderFrames(256, buf.data());
  double sum_sq = 0.0;
  for (float s : buf) sum_sq += static_cast<double>(s) * s;
  CHECK(sum_sq > 0.0);
}

TEST_CASE("Synth: concurrent renderFrames vs noteOn stays finite") {
  moire::Synth synth;
  synth.setSampleRate(48000.0);
  auto sine = moire::generate_sine_table(moire::kFrameSize);
  synth.loadWavetable(sine, 1);

  std::atomic<bool> stop{false};
  std::thread mutator([&] {
    int i = 0;
    while (!stop.load(std::memory_order_relaxed)) {
      const int midi = 60 + (i % 12);
      if (i % 2 == 0) synth.noteOn(midi, 100);
      else synth.noteOff(midi);
      ++i;
    }
  });

  bool ok = true;
  std::vector<float> buf(256, 0.0f);
  for (int iter = 0; iter < 5000; ++iter) {
    synth.renderFrames(256, buf.data());
    for (float s : buf) {
      if (!std::isfinite(s)) { ok = false; break; }
    }
    if (!ok) break;
  }
  stop.store(true, std::memory_order_relaxed);
  mutator.join();
  CHECK(ok);
}
