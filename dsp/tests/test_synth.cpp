#include <doctest/doctest.h>
#include <moire/sine_table.hpp>
#include <moire/synth.hpp>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <thread>
#include <vector>

TEST_CASE("Synth: LFO free-run rate is reflected when sync is off") {
  moire::Synth synth;
  synth.setSampleRate(48000.0);
  synth.setLfoRate(5.0);
  CHECK(synth.lfoRateHz() == doctest::Approx(5.0));
}

TEST_CASE("Synth: LFO sync 1/4 at 120 bpm is 2 Hz") {
  moire::Synth synth;
  synth.setSampleRate(48000.0);
  synth.setTempoBpm(120.0);
  synth.setLfoSyncDivision(2);  // 1/4
  synth.setLfoSyncEnabled(true);
  CHECK(synth.lfoRateHz() == doctest::Approx(2.0));
}

TEST_CASE("Synth: LFO sync 1/8 at 120 bpm is 4 Hz") {
  moire::Synth synth;
  synth.setSampleRate(48000.0);
  synth.setTempoBpm(120.0);
  synth.setLfoSyncDivision(3);  // 1/8
  synth.setLfoSyncEnabled(true);
  CHECK(synth.lfoRateHz() == doctest::Approx(4.0));
}

TEST_CASE("Synth: LFO sync 1/8 triplet at 120 bpm is 6 Hz") {
  moire::Synth synth;
  synth.setSampleRate(48000.0);
  synth.setTempoBpm(120.0);
  synth.setLfoSyncDivision(7);  // 1/8T
  synth.setLfoSyncEnabled(true);
  CHECK(synth.lfoRateHz() == doctest::Approx(6.0));
}

TEST_CASE("Synth: turning sync off restores the free-run rate") {
  moire::Synth synth;
  synth.setSampleRate(48000.0);
  synth.setLfoRate(5.0);
  synth.setTempoBpm(120.0);
  synth.setLfoSyncDivision(2);
  synth.setLfoSyncEnabled(true);
  CHECK(synth.lfoRateHz() == doctest::Approx(2.0));
  synth.setLfoSyncEnabled(false);
  CHECK(synth.lfoRateHz() == doctest::Approx(5.0));
}

TEST_CASE("Synth: changing bpm while synced updates the rate") {
  moire::Synth synth;
  synth.setSampleRate(48000.0);
  synth.setLfoSyncDivision(2);  // 1/4
  synth.setLfoSyncEnabled(true);
  synth.setTempoBpm(120.0);
  CHECK(synth.lfoRateHz() == doctest::Approx(2.0));
  synth.setTempoBpm(60.0);
  CHECK(synth.lfoRateHz() == doctest::Approx(1.0));
}

TEST_CASE("apply_lfo_polarity: bipolar passes value through") {
  CHECK(moire::apply_lfo_polarity(-1.0f, false) == doctest::Approx(-1.0f));
  CHECK(moire::apply_lfo_polarity(1.0f, false) == doctest::Approx(1.0f));
  CHECK(moire::apply_lfo_polarity(0.0f, false) == doctest::Approx(0.0f));
}

TEST_CASE("apply_lfo_polarity: unipolar maps to [0, 1]") {
  CHECK(moire::apply_lfo_polarity(-1.0f, true) == doctest::Approx(0.0f));
  CHECK(moire::apply_lfo_polarity(1.0f, true) == doctest::Approx(1.0f));
  CHECK(moire::apply_lfo_polarity(0.0f, true) == doctest::Approx(0.5f));
}

TEST_CASE("Synth: filter drive changes the output") {
  auto render = [](double drive) {
    moire::Synth synth;
    synth.setSampleRate(48000.0);
    auto sine = moire::generate_sine_table(moire::kFrameSize);
    synth.loadWavetable(sine, 1);
    synth.setFilterType(0);  // LPF
    synth.setFilterCutoff(15000.0);
    synth.setFilterResonance(0.707);
    synth.setFilterDrive(drive);
    synth.noteOn(69, 127);
    std::vector<float> buf(2048, 0.0f), bufR(2048, 0.0f);
    synth.renderFrames(2048, buf.data(), bufR.data());
    return buf;
  };
  const auto clean = render(0.0);
  const auto driven = render(1.0);
  bool differs = false;
  for (std::size_t i = 0; i < clean.size(); ++i) {
    if (std::abs(clean[i] - driven[i]) > 1e-4f) { differs = true; break; }
  }
  CHECK(differs);
}

TEST_CASE("Synth: osc1 phase warp changes the output") {
  auto render = [](double warp) {
    moire::Synth synth;
    synth.setSampleRate(48000.0);
    auto sine = moire::generate_sine_table(moire::kFrameSize);
    synth.loadWavetable(sine, 1);
    synth.setOsc1Warp(warp);
    synth.noteOn(69, 100);
    std::vector<float> buf(2048, 0.0f), bufR(2048, 0.0f);
    synth.renderFrames(2048, buf.data(), bufR.data());
    return buf;
  };
  const auto clean = render(0.0);
  const auto warped = render(0.8);
  bool differs = false;
  for (std::size_t i = 0; i < clean.size(); ++i) {
    if (std::abs(clean[i] - warped[i]) > 1e-4f) { differs = true; break; }
  }
  CHECK(differs);
}

TEST_CASE("Synth: mod slot Lfo->OscWarp modulates the output") {
  auto render = [](bool routeWarp) {
    moire::Synth synth;
    synth.setSampleRate(48000.0);
    auto sine = moire::generate_sine_table(moire::kFrameSize);
    synth.loadWavetable(sine, 1);
    synth.setLfoRate(5.0);
    synth.setLfoPolarity(1);  // unipolar → warp が [0, amount] で揺れる
    if (routeWarp) synth.setModSlot(0, 1, 7, 1.0);  // Lfo -> OscWarp
    synth.noteOn(69, 100);
    std::vector<float> buf(2048, 0.0f), bufR(2048, 0.0f);
    synth.renderFrames(2048, buf.data(), bufR.data());
    return buf;
  };
  const auto noWarp = render(false);
  const auto warpMod = render(true);
  bool differs = false;
  for (std::size_t i = 0; i < noWarp.size(); ++i) {
    if (std::abs(noWarp[i] - warpMod[i]) > 1e-4f) { differs = true; break; }
  }
  CHECK(differs);
}

TEST_CASE("Synth: osc1 hard sync changes the output") {
  auto render = [](double sync) {
    moire::Synth synth;
    synth.setSampleRate(48000.0);
    auto sine = moire::generate_sine_table(moire::kFrameSize);
    synth.loadWavetable(sine, 1);
    synth.setOsc1Sync(sync);
    synth.noteOn(69, 100);
    std::vector<float> buf(2048, 0.0f), bufR(2048, 0.0f);
    synth.renderFrames(2048, buf.data(), bufR.data());
    return buf;
  };
  const auto clean = render(0.0);
  const auto synced = render(0.5);
  bool differs = false;
  for (std::size_t i = 0; i < clean.size(); ++i) {
    if (std::abs(clean[i] - synced[i]) > 1e-4f) { differs = true; break; }
  }
  CHECK(differs);
}

TEST_CASE("Synth: mod slot Lfo->OscSync modulates the output") {
  auto render = [](bool routeSync) {
    moire::Synth synth;
    synth.setSampleRate(48000.0);
    auto sine = moire::generate_sine_table(moire::kFrameSize);
    synth.loadWavetable(sine, 1);
    synth.setLfoRate(5.0);
    synth.setLfoPolarity(1);  // unipolar → sync が [0, amount] で揺れる
    if (routeSync) synth.setModSlot(0, 1, 8, 1.0);  // Lfo -> OscSync
    synth.noteOn(69, 100);
    std::vector<float> buf(2048, 0.0f), bufR(2048, 0.0f);
    synth.renderFrames(2048, buf.data(), bufR.data());
    return buf;
  };
  const auto noSync = render(false);
  const auto syncMod = render(true);
  bool differs = false;
  for (std::size_t i = 0; i < noSync.size(); ++i) {
    if (std::abs(noSync[i] - syncMod[i]) > 1e-4f) { differs = true; break; }
  }
  CHECK(differs);
}

TEST_CASE("Synth: FM amount changes the output (osc2 modulates osc1)") {
  auto render = [](double fm) {
    moire::Synth synth;
    synth.setSampleRate(48000.0);
    auto sine = moire::generate_sine_table(moire::kFrameSize);
    synth.loadWavetable(sine, 1);
    synth.setOsc2Detune(12.0);  // osc2 を 1 オクターブ上に (FM モジュレータ)
    synth.setFmAmount(fm);
    synth.noteOn(69, 100);
    std::vector<float> buf(2048, 0.0f), bufR(2048, 0.0f);
    synth.renderFrames(2048, buf.data(), bufR.data());
    return buf;
  };
  const auto clean = render(0.0);
  const auto fmmed = render(0.6);
  bool differs = false;
  for (std::size_t i = 0; i < clean.size(); ++i) {
    if (std::abs(clean[i] - fmmed[i]) > 1e-4f) { differs = true; break; }
  }
  CHECK(differs);
}

TEST_CASE("Synth: FM 0 leaves the output unchanged (bypass)") {
  auto render = [](bool setFm) {
    moire::Synth synth;
    synth.setSampleRate(48000.0);
    auto sine = moire::generate_sine_table(moire::kFrameSize);
    synth.loadWavetable(sine, 1);
    synth.setOsc2Detune(12.0);
    if (setFm) synth.setFmAmount(0.0);
    synth.noteOn(69, 100);
    std::vector<float> buf(2048, 0.0f), bufR(2048, 0.0f);
    synth.renderFrames(2048, buf.data(), bufR.data());
    return buf;
  };
  const auto baseline = render(false);
  const auto withFmZero = render(true);
  for (std::size_t i = 0; i < baseline.size(); ++i) {
    CHECK(baseline[i] == doctest::Approx(withFmZero[i]).epsilon(1e-6));
  }
}

TEST_CASE("Synth: mod slot Lfo->FmAmount modulates the output") {
  auto render = [](bool routeFm) {
    moire::Synth synth;
    synth.setSampleRate(48000.0);
    auto sine = moire::generate_sine_table(moire::kFrameSize);
    synth.loadWavetable(sine, 1);
    synth.setOsc2Detune(12.0);
    synth.setLfoRate(5.0);
    synth.setLfoPolarity(1);  // unipolar → fm が [0, amount] で揺れる
    if (routeFm) synth.setModSlot(0, 1, 9, 1.0);  // Lfo -> FmAmount
    synth.noteOn(69, 100);
    std::vector<float> buf(2048, 0.0f), bufR(2048, 0.0f);
    synth.renderFrames(2048, buf.data(), bufR.data());
    return buf;
  };
  const auto noFm = render(false);
  const auto fmMod = render(true);
  bool differs = false;
  for (std::size_t i = 0; i < noFm.size(); ++i) {
    if (std::abs(noFm[i] - fmMod[i]) > 1e-4f) { differs = true; break; }
  }
  CHECK(differs);
}

TEST_CASE("Synth: unipolar polarity changes cutoff-modulated output vs bipolar") {
  auto render = [](int polarity) {
    moire::Synth synth;
    synth.setSampleRate(48000.0);
    auto sine = moire::generate_sine_table(moire::kFrameSize);
    synth.loadWavetable(sine, 1);
    synth.setFilterCutoff(800.0);
    synth.setLfoRate(5.0);
    synth.setLfoDepth(1.0);
    synth.setLfoDestination(2);  // Cutoff
    synth.setLfoPolarity(polarity);
    synth.noteOn(69, 100);
    std::vector<float> buf(2048, 0.0f), bufR(2048, 0.0f);
    synth.renderFrames(2048, buf.data(), bufR.data());
    return buf;
  };
  const auto bipolar = render(0);
  const auto unipolar = render(1);
  bool differs = false;
  for (std::size_t i = 0; i < bipolar.size(); ++i) {
    if (std::abs(bipolar[i] - unipolar[i]) > 1e-4f) { differs = true; break; }
  }
  CHECK(differs);
}

TEST_CASE("Synth: LFO curve preset changes cutoff-modulated output") {
  auto render = [](bool customCurve) {
    moire::Synth synth;
    synth.setSampleRate(48000.0);
    auto sine = moire::generate_sine_table(moire::kFrameSize);
    synth.loadWavetable(sine, 1);
    synth.setFilterCutoff(800.0);
    synth.setLfoRate(5.0);
    synth.setLfoDepth(1.0);
    synth.setLfoDestination(2);  // Cutoff
    if (customCurve) synth.setLfoCurvePreset(2);  // Wobble2
    synth.noteOn(69, 100);
    std::vector<float> buf(2048, 0.0f), bufR(2048, 0.0f);
    synth.renderFrames(2048, buf.data(), bufR.data());
    return buf;
  };
  const auto sineLfo = render(false);
  const auto custom = render(true);
  bool differs = false;
  for (std::size_t i = 0; i < sineLfo.size(); ++i) {
    if (std::abs(sineLfo[i] - custom[i]) > 1e-4f) { differs = true; break; }
  }
  CHECK(differs);
}

TEST_CASE("Synth: WUB cutoff-wobble LFO actively shapes the patch output") {
  // 倍音豊富なノコギリ波に LPF をかけた WUB 相当の構成で、LFO を cutoff に効かせた場合と
  // 効かせない場合 (dest=None) の出力が大きく異なることを確認する (= ワブル LFO が音を動かしている)。
  auto render = [](int destination) {
    moire::Synth synth;
    synth.setSampleRate(48000.0);
    std::vector<float> saw(moire::kFrameSize);
    for (std::size_t i = 0; i < saw.size(); ++i) {
      saw[i] = 2.0f * static_cast<float>(i) / static_cast<float>(saw.size() - 1) - 1.0f;
    }
    synth.loadWavetable(saw, 1);
    synth.setFilterType(0);  // LPF
    synth.setFilterCutoff(400.0);
    synth.setAttack(0.002);
    synth.setSustain(1.0);
    synth.setLfoRate(5.0);
    synth.setLfoDepth(1.0);
    synth.setLfoPolarity(1);        // unipolar
    synth.setLfoCurvePreset(2);     // Wobble2 custom curve
    synth.setLfoDestination(destination);
    synth.noteOn(48, 110);
    std::vector<float> buf(24000, 0.0f), bufR(24000, 0.0f);  // 0.5 秒
    synth.renderFrames(24000, buf.data(), bufR.data());
    return buf;
  };
  const auto wobble = render(2);  // Cutoff
  const auto noMod = render(0);   // None
  double meanAbsDiff = 0.0;
  for (std::size_t i = 0; i < wobble.size(); ++i) {
    meanAbsDiff += std::abs(wobble[i] - noMod[i]);
  }
  meanAbsDiff /= wobble.size();
  // LFO が cutoff を開閉している分、出力は明確に変化する。
  CHECK(meanAbsDiff > 0.01);
}

TEST_CASE("Synth: mod slot (Lfo->Cutoff) equals the single LFO destination") {
  auto renderSlot = [](bool useSlot) {
    moire::Synth synth;
    synth.setSampleRate(48000.0);
    auto sine = moire::generate_sine_table(moire::kFrameSize);
    synth.loadWavetable(sine, 1);
    synth.setFilterCutoff(800.0);
    synth.setLfoRate(5.0);
    if (useSlot) {
      synth.setModSlot(0, 1, 2, 0.7);  // Lfo -> Cutoff, amount 0.7
    } else {
      synth.setLfoDepth(0.7);
      synth.setLfoDestination(2);  // Cutoff
    }
    synth.noteOn(69, 100);
    std::vector<float> buf(2048, 0.0f), bufR(2048, 0.0f);
    synth.renderFrames(2048, buf.data(), bufR.data());
    return buf;
  };
  const auto viaSlot = renderSlot(true);
  const auto viaSingle = renderSlot(false);
  for (std::size_t i = 0; i < viaSlot.size(); ++i) {
    CHECK(viaSlot[i] == doctest::Approx(viaSingle[i]).epsilon(1e-5));
  }
}

TEST_CASE("Synth: two mod slots route the LFO to multiple destinations at once") {
  auto render = [](bool addVolumeSlot) {
    moire::Synth synth;
    synth.setSampleRate(48000.0);
    auto sine = moire::generate_sine_table(moire::kFrameSize);
    synth.loadWavetable(sine, 1);
    synth.setFilterCutoff(800.0);
    synth.setLfoRate(5.0);
    synth.setModSlot(0, 1, 2, 0.7);                     // Lfo -> Cutoff
    if (addVolumeSlot) synth.setModSlot(1, 1, 3, 0.8);  // Lfo -> Volume
    synth.noteOn(69, 100);
    std::vector<float> buf(2048, 0.0f), bufR(2048, 0.0f);
    synth.renderFrames(2048, buf.data(), bufR.data());
    return buf;
  };
  const auto cutoffOnly = render(false);
  const auto cutoffPlusVol = render(true);
  bool differs = false;
  for (std::size_t i = 0; i < cutoffOnly.size(); ++i) {
    if (std::abs(cutoffOnly[i] - cutoffPlusVol[i]) > 1e-4f) { differs = true; break; }
  }
  CHECK(differs);
}

TEST_CASE("Synth: mod slot Lfo->FilterDrive modulates the output") {
  // base drive 0 のまま、LFO を FilterDrive (dest=6) へルーティングすると、
  // ワブルに合わせて入力段の飽和量が揺れ、出力が変化する。
  auto render = [](bool routeDrive) {
    moire::Synth synth;
    synth.setSampleRate(48000.0);
    auto sine = moire::generate_sine_table(moire::kFrameSize);
    synth.loadWavetable(sine, 1);
    synth.setFilterType(0);  // LPF
    synth.setFilterCutoff(15000.0);
    synth.setFilterResonance(0.707);
    synth.setLfoRate(5.0);
    synth.setLfoPolarity(1);  // unipolar → drive が [0, amount] で揺れる
    if (routeDrive) synth.setModSlot(0, 1, 6, 1.0);  // Lfo -> FilterDrive
    synth.noteOn(69, 127);
    std::vector<float> buf(2048, 0.0f), bufR(2048, 0.0f);
    synth.renderFrames(2048, buf.data(), bufR.data());
    return buf;
  };
  const auto noDrive = render(false);
  const auto driveMod = render(true);
  bool differs = false;
  for (std::size_t i = 0; i < noDrive.size(); ++i) {
    if (std::abs(noDrive[i] - driveMod[i]) > 1e-4f) { differs = true; break; }
  }
  CHECK(differs);
}

TEST_CASE("Synth: all mod slots None leaves output unchanged") {
  auto render = [](bool touchSlots) {
    moire::Synth synth;
    synth.setSampleRate(48000.0);
    auto sine = moire::generate_sine_table(moire::kFrameSize);
    synth.loadWavetable(sine, 1);
    synth.setFilterCutoff(800.0);
    synth.setLfoRate(5.0);
    synth.setLfoDepth(0.7);
    synth.setLfoDestination(2);  // Cutoff (single dest)
    if (touchSlots) {
      synth.setModSlot(0, 0, 0, 0.0);  // None
      synth.setModSlot(1, 1, 2, 0.0);  // Lfo -> Cutoff だが amount 0
    }
    synth.noteOn(69, 100);
    std::vector<float> buf(2048, 0.0f), bufR(2048, 0.0f);
    synth.renderFrames(2048, buf.data(), bufR.data());
    return buf;
  };
  const auto base = render(false);
  const auto withInertSlots = render(true);
  for (std::size_t i = 0; i < base.size(); ++i) {
    CHECK(base[i] == doctest::Approx(withInertSlots[i]).epsilon(1e-6));
  }
}

TEST_CASE("Synth: mod source AmpEnv routed to cutoff changes output vs not routed") {
  // エンベロープ設定は固定し、AmpEnv(3) を Cutoff へ繋ぐか否かで出力が変わることを確認する
  // (= 音量を介した違いではなく、エンベロープがソースとして cutoff を動かしている)。
  auto render = [](bool routeEnv) {
    moire::Synth synth;
    synth.setSampleRate(48000.0);
    std::vector<float> saw(moire::kFrameSize);
    for (std::size_t i = 0; i < saw.size(); ++i) {
      saw[i] = 2.0f * static_cast<float>(i) / static_cast<float>(saw.size() - 1) - 1.0f;
    }
    synth.loadWavetable(saw, 1);
    synth.setFilterType(0);  // LPF
    synth.setFilterCutoff(400.0);
    synth.setAttack(0.001);
    synth.setDecay(0.15);
    synth.setSustain(0.3);
    if (routeEnv) synth.setModSlot(0, 3, 2, 1.0);  // AmpEnv -> Cutoff
    synth.setModSlotPolarity(0, 1);  // unipolar
    synth.noteOn(48, 100);
    std::vector<float> buf(8192, 0.0f), bufR(8192, 0.0f);
    synth.renderFrames(8192, buf.data(), bufR.data());
    return buf;
  };
  const auto noRoute = render(false);
  const auto routed = render(true);
  double meanAbsDiff = 0.0;
  for (std::size_t i = 0; i < noRoute.size(); ++i) {
    meanAbsDiff += std::abs(noRoute[i] - routed[i]);
  }
  meanAbsDiff /= noRoute.size();
  CHECK(meanAbsDiff > 0.01);
}

TEST_CASE("Synth: second LFO (source=5) routed to cutoff modulates the output") {
  // LFO2 を別レートで設定し source=5 で Cutoff へ繋ぐと、繋がない場合と出力が変わる。
  auto render = [](bool routeLfo2) {
    moire::Synth synth;
    synth.setSampleRate(48000.0);
    auto sine = moire::generate_sine_table(moire::kFrameSize);
    synth.loadWavetable(sine, 1);
    synth.setFilterType(0);
    synth.setFilterCutoff(800.0);
    synth.setLfo2Rate(7.0);  // LFO1 とは別レート
    if (routeLfo2) synth.setModSlot(0, 5, 2, 0.7);  // LFO2 -> Cutoff
    synth.setModSlotPolarity(0, 1);  // unipolar
    synth.noteOn(69, 100);
    std::vector<float> buf(4096, 0.0f), bufR(4096, 0.0f);
    synth.renderFrames(4096, buf.data(), bufR.data());
    return buf;
  };
  const auto noRoute = render(false);
  const auto routed = render(true);
  bool differs = false;
  for (std::size_t i = 0; i < noRoute.size(); ++i) {
    if (std::abs(noRoute[i] - routed[i]) > 1e-4f) { differs = true; break; }
  }
  CHECK(differs);
}

TEST_CASE("Synth: mod source FilterEnv routed to drive changes output vs not routed") {
  // FilterEnv(4) を FilterDrive へ繋ぐか否かで出力が変わる。
  auto render = [](bool routeEnv) {
    moire::Synth synth;
    synth.setSampleRate(48000.0);
    std::vector<float> saw(moire::kFrameSize);
    for (std::size_t i = 0; i < saw.size(); ++i) {
      saw[i] = 2.0f * static_cast<float>(i) / static_cast<float>(saw.size() - 1) - 1.0f;
    }
    synth.loadWavetable(saw, 1);
    synth.setFilterType(0);
    synth.setFilterCutoff(12000.0);
    synth.setFilterResonance(0.707);
    synth.setAttack(0.001);
    synth.setSustain(1.0);
    synth.setFilterEnvAttack(0.001);
    synth.setFilterEnvDecay(0.2);
    synth.setFilterEnvSustain(0.2);
    if (routeEnv) synth.setModSlot(0, 4, 6, 1.0);  // FilterEnv -> FilterDrive
    synth.setModSlotPolarity(0, 1);  // unipolar
    synth.noteOn(48, 110);
    std::vector<float> buf(8192, 0.0f), bufR(8192, 0.0f);
    synth.renderFrames(8192, buf.data(), bufR.data());
    return buf;
  };
  const auto noRoute = render(false);
  const auto routed = render(true);
  double meanAbsDiff = 0.0;
  for (std::size_t i = 0; i < noRoute.size(); ++i) {
    meanAbsDiff += std::abs(noRoute[i] - routed[i]);
  }
  meanAbsDiff /= noRoute.size();
  CHECK(meanAbsDiff > 0.001);
}

TEST_CASE("Synth: mod slots beyond the legacy four can route (slot index 5)") {
  // kModSlots >= 6 であれば、index 5 のスロットへのルーティングが出力に効く。
  static_assert(moire::Synth::kModSlots >= 6, "need at least 6 mod slots");
  auto render = [](bool useHighSlot) {
    moire::Synth synth;
    synth.setSampleRate(48000.0);
    auto sine = moire::generate_sine_table(moire::kFrameSize);
    synth.loadWavetable(sine, 1);
    synth.setFilterCutoff(800.0);
    synth.setLfoRate(5.0);
    if (useHighSlot) synth.setModSlot(5, 1, 2, 0.7);  // Lfo -> Cutoff (上位スロット)
    synth.noteOn(69, 100);
    std::vector<float> buf(2048, 0.0f), bufR(2048, 0.0f);
    synth.renderFrames(2048, buf.data(), bufR.data());
    return buf;
  };
  const auto off = render(false);
  const auto on = render(true);
  bool differs = false;
  for (std::size_t i = 0; i < off.size(); ++i) {
    if (std::abs(off[i] - on[i]) > 1e-4f) { differs = true; break; }
  }
  CHECK(differs);
}

TEST_CASE("Synth: per-slot polarity is consulted independently of global polarity") {
  // グローバル polarity を bipolar 固定にしたまま、スロット0 の polarity を
  // bipolar / unipolar で切り替えると出力が変わる (= 接続ごとの polarity が効く)。
  auto render = [](int slotPolarity) {
    moire::Synth synth;
    synth.setSampleRate(48000.0);
    auto sine = moire::generate_sine_table(moire::kFrameSize);
    synth.loadWavetable(sine, 1);
    synth.setFilterCutoff(800.0);
    synth.setLfoRate(5.0);
    synth.setLfoPolarity(0);             // グローバルは bipolar 固定
    synth.setModSlot(0, 1, 2, 0.7);      // Lfo -> Cutoff
    synth.setModSlotPolarity(0, slotPolarity);
    synth.noteOn(69, 100);
    std::vector<float> buf(2048, 0.0f), bufR(2048, 0.0f);
    synth.renderFrames(2048, buf.data(), bufR.data());
    return buf;
  };
  const auto slotBipolar = render(0);
  const auto slotUnipolar = render(1);
  bool differs = false;
  for (std::size_t i = 0; i < slotBipolar.size(); ++i) {
    if (std::abs(slotBipolar[i] - slotUnipolar[i]) > 1e-4f) { differs = true; break; }
  }
  CHECK(differs);
}

TEST_CASE("Synth: a slot with default polarity inherits the global polarity") {
  // polarity 未指定(継承)のスロットは、グローバル polarity を明示指定した場合と一致する。
  auto render = [](bool explicitUnipolar) {
    moire::Synth synth;
    synth.setSampleRate(48000.0);
    auto sine = moire::generate_sine_table(moire::kFrameSize);
    synth.loadWavetable(sine, 1);
    synth.setFilterCutoff(800.0);
    synth.setLfoRate(5.0);
    synth.setLfoPolarity(1);             // グローバルは unipolar
    synth.setModSlot(0, 1, 2, 0.7);      // Lfo -> Cutoff
    if (explicitUnipolar) synth.setModSlotPolarity(0, 1);  // 明示 unipolar
    // explicitUnipolar=false のときは setModSlotPolarity を呼ばず継承(-1)のまま。
    synth.noteOn(69, 100);
    std::vector<float> buf(2048, 0.0f), bufR(2048, 0.0f);
    synth.renderFrames(2048, buf.data(), bufR.data());
    return buf;
  };
  const auto inherited = render(false);
  const auto explicitPol = render(true);
  for (std::size_t i = 0; i < inherited.size(); ++i) {
    CHECK(inherited[i] == doctest::Approx(explicitPol[i]).epsilon(1e-6));
  }
}

TEST_CASE("Synth: each slot resolves its own polarity independently") {
  // slot0 を unipolar 固定にしたうえで slot1 の polarity を変えると出力が変わる。
  // (= スロットごとに自分の polarity を参照しており、slot0 の値を共有していない)
  auto render = [](int slot1Polarity) {
    moire::Synth synth;
    synth.setSampleRate(48000.0);
    auto sine = moire::generate_sine_table(moire::kFrameSize);
    synth.loadWavetable(sine, 1);
    synth.setFilterType(0);  // LPF
    synth.setFilterCutoff(15000.0);
    synth.setLfoRate(5.0);
    synth.setLfoPolarity(0);             // グローバル bipolar
    synth.setModSlot(0, 1, 2, 0.7);      // slot0: Lfo -> Cutoff
    synth.setModSlotPolarity(0, 1);      // slot0 は unipolar 固定
    synth.setModSlot(1, 1, 6, 1.0);      // slot1: Lfo -> FilterDrive
    synth.setModSlotPolarity(1, slot1Polarity);
    synth.noteOn(69, 110);
    std::vector<float> buf(2048, 0.0f), bufR(2048, 0.0f);
    synth.renderFrames(2048, buf.data(), bufR.data());
    return buf;
  };
  const auto slot1Bipolar = render(0);
  const auto slot1Unipolar = render(1);
  bool differs = false;
  for (std::size_t i = 0; i < slot1Bipolar.size(); ++i) {
    if (std::abs(slot1Bipolar[i] - slot1Unipolar[i]) > 1e-4f) { differs = true; break; }
  }
  CHECK(differs);
}

TEST_CASE("Synth: mod source Velocity routes note velocity to cutoff") {
  // source=Velocity(2) を Cutoff へ繋ぐと、ノートオン時の velocity の違いで出力が変わる。
  auto render = [](int velocity) {
    moire::Synth synth;
    synth.setSampleRate(48000.0);
    std::vector<float> saw(moire::kFrameSize);
    for (std::size_t i = 0; i < saw.size(); ++i) {
      saw[i] = 2.0f * static_cast<float>(i) / static_cast<float>(saw.size() - 1) - 1.0f;
    }
    synth.loadWavetable(saw, 1);
    synth.setFilterType(0);  // LPF
    synth.setFilterCutoff(400.0);
    synth.setAttack(0.002);
    synth.setSustain(1.0);
    synth.setModSlot(0, 2, 2, 1.0);          // Velocity -> Cutoff
    synth.setModSlotPolarity(0, 1);          // unipolar (velocity[0,1] を素直に使う)
    synth.noteOn(48, velocity);
    std::vector<float> buf(4096, 0.0f), bufR(4096, 0.0f);
    synth.renderFrames(4096, buf.data(), bufR.data());
    return buf;
  };
  const auto soft = render(30);
  const auto hard = render(120);
  double meanAbsDiff = 0.0;
  for (std::size_t i = 0; i < soft.size(); ++i) {
    meanAbsDiff += std::abs(soft[i] - hard[i]);
  }
  meanAbsDiff /= soft.size();
  CHECK(meanAbsDiff > 0.01);
}

TEST_CASE("Synth: per-slot polarity also applies to a Velocity source") {
  // 同一 velocity でも、velocity ソースのスロット polarity を bipolar / unipolar で
  // 切り替えると cutoff へのオフセットが変わり出力が変化する。
  auto render = [](int slotPolarity) {
    moire::Synth synth;
    synth.setSampleRate(48000.0);
    std::vector<float> saw(moire::kFrameSize);
    for (std::size_t i = 0; i < saw.size(); ++i) {
      saw[i] = 2.0f * static_cast<float>(i) / static_cast<float>(saw.size() - 1) - 1.0f;
    }
    synth.loadWavetable(saw, 1);
    synth.setFilterType(0);  // LPF
    synth.setFilterCutoff(400.0);
    synth.setAttack(0.002);
    synth.setSustain(1.0);
    synth.setModSlot(0, 2, 2, 1.0);  // Velocity -> Cutoff
    synth.setModSlotPolarity(0, slotPolarity);
    synth.noteOn(48, 100);
    std::vector<float> buf(4096, 0.0f), bufR(4096, 0.0f);
    synth.renderFrames(4096, buf.data(), bufR.data());
    return buf;
  };
  const auto bipolar = render(0);
  const auto unipolar = render(1);
  double meanAbsDiff = 0.0;
  for (std::size_t i = 0; i < bipolar.size(); ++i) {
    meanAbsDiff += std::abs(bipolar[i] - unipolar[i]);
  }
  meanAbsDiff /= bipolar.size();
  CHECK(meanAbsDiff > 0.01);
}

TEST_CASE("Synth: default has no active voice and outputs silence") {
  moire::Synth synth;
  synth.setSampleRate(48000.0);
  CHECK(synth.activeVoiceCount() == 0);
  std::vector<float> buf(256, 1.0f);
  std::vector<float> bufR(256, 1.0f);
  synth.renderFrames(256, buf.data(), bufR.data());
  for (float s : buf) CHECK(s == 0.0f);
  for (float s : bufR) CHECK(s == 0.0f);
}

TEST_CASE("Synth: noteOn produces non-zero output once a wavetable is loaded") {
  moire::Synth synth;
  synth.setSampleRate(48000.0);
  auto sine = moire::generate_sine_table(moire::kFrameSize);
  synth.loadWavetable(sine, 1);
  synth.noteOn(69, 100);  // A4 = 440 Hz
  CHECK(synth.activeVoiceCount() == 1);

  std::vector<float> buf(1024, 0.0f);
  std::vector<float> bufR(1024, 0.0f);
  synth.renderFrames(1024, buf.data(), bufR.data());
  double sum_sq = 0.0;
  for (float s : buf) sum_sq += static_cast<double>(s) * s;
  CHECK(sum_sq > 0.0);
}

TEST_CASE("Synth: distortion None mode is bypass regardless of drive") {
  auto render = [](bool set_drive) {
    moire::Synth synth;
    synth.setSampleRate(48000.0);
    auto sine = moire::generate_sine_table(moire::kFrameSize);
    synth.loadWavetable(sine, 1);
    synth.setDistortionMode(0);  // None
    if (set_drive) synth.setDistortionDrive(1.0);
    synth.noteOn(69, 100);
    std::vector<float> buf(1024, 0.0f), bufR(1024, 0.0f);
    synth.renderFrames(1024, buf.data(), bufR.data());
    return buf;
  };
  const auto baseline = render(false);
  const auto with_drive = render(true);
  for (std::size_t i = 0; i < baseline.size(); ++i) {
    CHECK(baseline[i] == doctest::Approx(with_drive[i]).epsilon(1e-6));
  }
}

TEST_CASE("Synth: enabling hard distortion changes the output") {
  auto render = [](bool distort) {
    moire::Synth synth;
    synth.setSampleRate(48000.0);
    auto sine = moire::generate_sine_table(moire::kFrameSize);
    synth.loadWavetable(sine, 1);
    if (distort) {
      synth.setDistortionMode(3);  // Hard
      synth.setDistortionDrive(1.0);
    }
    synth.noteOn(69, 100);
    std::vector<float> buf(1024, 0.0f), bufR(1024, 0.0f);
    synth.renderFrames(1024, buf.data(), bufR.data());
    return buf;
  };
  const auto clean = render(false);
  const auto dirty = render(true);
  bool differs = false;
  for (std::size_t i = 0; i < clean.size(); ++i) {
    if (std::abs(clean[i] - dirty[i]) > 1e-4f) { differs = true; break; }
  }
  CHECK(differs);
}

TEST_CASE("Synth: noteOff stops the corresponding voice after release") {
  moire::Synth synth;
  synth.setSampleRate(48000.0);
  synth.setAttack(0.0001);
  synth.setDecay(0.0001);
  synth.setSustain(1.0);
  synth.setRelease(0.0001);  // ~5 samples で 0 に到達
  auto sine = moire::generate_sine_table(moire::kFrameSize);
  synth.loadWavetable(sine, 1);
  synth.noteOn(69, 100);
  synth.noteOff(69);

  std::vector<float> buf(512, 1.0f);
  std::vector<float> bufR(512, 1.0f);
  synth.renderFrames(512, buf.data(), bufR.data());
  // Release 完了で voice が自動解放される。
  CHECK(synth.activeVoiceCount() == 0);
  // 末尾 256 sample は完全に 0。
  for (int i = 256; i < 512; ++i) CHECK(buf[i] == 0.0f);
  for (int i = 256; i < 512; ++i) CHECK(bufR[i] == 0.0f);
}

TEST_CASE("Synth: polyphonic multi-note playback sums voices") {
  moire::Synth synth;
  synth.setSampleRate(48000.0);
  synth.setAttack(0.0001);
  synth.setDecay(0.0001);
  synth.setSustain(1.0);
  synth.setRelease(0.0001);
  auto sine = moire::generate_sine_table(moire::kFrameSize);
  synth.loadWavetable(sine, 1);

  // C major triad
  synth.noteOn(60, 100);
  synth.noteOn(64, 100);
  synth.noteOn(67, 100);
  CHECK(synth.activeVoiceCount() == 3);

  std::vector<float> buf(2048, 0.0f);
  std::vector<float> bufR(2048, 0.0f);
  synth.renderFrames(2048, buf.data(), bufR.data());
  // 単音のときより和音のほうがピーク振幅が大きい (ほとんどの位相で和)
  // soft_clip により出力は ±1 以内に収まるが、和音のほうが単音より振幅が大きい
  float peak = 0.0f;
  for (float s : buf) peak = std::max(peak, std::abs(s));
  CHECK(peak > 0.9f);  // soft_clip 後でも 3 音和なら tanh の飽和付近に到達する
}

TEST_CASE("Synth: 25th note steals the oldest voice") {
  moire::Synth synth;
  synth.setSampleRate(48000.0);
  synth.setAttack(0.0001);
  synth.setDecay(0.0001);
  synth.setSustain(1.0);
  synth.setRelease(0.0001);
  auto sine = moire::generate_sine_table(moire::kFrameSize);
  synth.loadWavetable(sine, 1);

  for (int midi = 60; midi < 60 + 24; ++midi) synth.noteOn(midi, 100);
  CHECK(synth.activeVoiceCount() == 24);

  synth.noteOn(100, 100);  // 25 個目: 最古 (midi=60) が盗まれる
  CHECK(synth.activeVoiceCount() == 24);

  // 最古ノート 60 の noteOff は何もしない (もう active=true な midi=60 voice は存在しない)
  synth.noteOff(60);
  // 一度 render して Release があれば完了させる (この場合は no-op だが念のため)
  std::vector<float> warm(512);
  std::vector<float> warmR(512);
  synth.renderFrames(512, warm.data(), warmR.data());
  CHECK(synth.activeVoiceCount() == 24);

  // 100 の noteOff で envelope.noteOff → Release → 自動解放
  synth.noteOff(100);
  std::vector<float> tail(512);
  std::vector<float> tailR(512);
  synth.renderFrames(512, tail.data(), tailR.data());
  CHECK(synth.activeVoiceCount() == 23);
}

TEST_CASE("Synth: same-note retrigger reuses the existing voice") {
  moire::Synth synth;
  synth.setSampleRate(48000.0);
  synth.setAttack(0.0001);
  synth.setDecay(0.0001);
  synth.setSustain(1.0);
  synth.setRelease(0.0001);
  auto sine = moire::generate_sine_table(moire::kFrameSize);
  synth.loadWavetable(sine, 1);

  synth.noteOn(60, 100);
  CHECK(synth.activeVoiceCount() == 1);
  synth.noteOn(60, 120);  // 再トリガ
  CHECK(synth.activeVoiceCount() == 1);

  synth.noteOff(60);
  std::vector<float> buf(512);
  std::vector<float> bufR(512);
  synth.renderFrames(512, buf.data(), bufR.data());
  CHECK(synth.activeVoiceCount() == 0);
}

TEST_CASE("Synth: allNotesOff silences all voices") {
  moire::Synth synth;
  synth.setSampleRate(48000.0);
  synth.setAttack(0.0001);
  synth.setDecay(0.0001);
  synth.setSustain(1.0);
  synth.setRelease(0.0001);
  auto sine = moire::generate_sine_table(moire::kFrameSize);
  synth.loadWavetable(sine, 1);

  for (int midi = 60; midi < 60 + 5; ++midi) synth.noteOn(midi, 100);
  CHECK(synth.activeVoiceCount() == 5);
  synth.allNotesOff();

  std::vector<float> buf(512, 1.0f);
  std::vector<float> bufR(512, 1.0f);
  synth.renderFrames(512, buf.data(), bufR.data());
  CHECK(synth.activeVoiceCount() == 0);
  // 末尾 256 sample は完全に 0。
  for (int i = 256; i < 512; ++i) CHECK(buf[i] == 0.0f);
  for (int i = 256; i < 512; ++i) CHECK(bufR[i] == 0.0f);
}

TEST_CASE("Synth: loadWavetable propagates to all voices via shared store") {
  moire::Synth synth;
  synth.setSampleRate(48000.0);
  synth.setAttack(0.0001);
  synth.setDecay(0.0001);
  synth.setSustain(1.0);
  synth.setRelease(0.0001);
  // 最初は空テーブル -> 鳴らしても無音
  synth.noteOn(60, 100);
  std::vector<float> buf(256, 1.0f);
  std::vector<float> bufR(256, 1.0f);
  synth.renderFrames(256, buf.data(), bufR.data());
  for (float s : buf) CHECK(s == 0.0f);

  // wavetable load 後は鳴る
  auto sine = moire::generate_sine_table(moire::kFrameSize);
  synth.loadWavetable(sine, 1);
  for (float& s : buf) s = 0.0f;
  for (float& s : bufR) s = 0.0f;
  synth.renderFrames(256, buf.data(), bufR.data());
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
  std::vector<float> bufR(256, 0.0f);
  for (int iter = 0; iter < 5000; ++iter) {
    synth.renderFrames(256, buf.data(), bufR.data());
    for (float s : buf) {
      if (!std::isfinite(s)) { ok = false; break; }
    }
    if (!ok) break;
  }
  stop.store(true, std::memory_order_relaxed);
  mutator.join();
  CHECK(ok);
}

TEST_CASE("Synth: envelope release leaves voice active during fade then auto-deallocates") {
  moire::Synth synth;
  synth.setSampleRate(48000.0);
  synth.setAttack(0.001);
  synth.setDecay(0.001);
  synth.setSustain(0.8);
  synth.setRelease(0.05);  // 2400 sample fade
  auto sine = moire::generate_sine_table(moire::kFrameSize);
  synth.loadWavetable(sine, 1);
  synth.noteOn(69, 100);

  std::vector<float> warm(512);
  std::vector<float> warmR(512);
  synth.renderFrames(512, warm.data(), warmR.data());  // attack/decay 終了、sustain に到達
  CHECK(synth.activeVoiceCount() == 1);

  synth.noteOff(69);
  // Release 中は active が維持される。
  std::vector<float> mid(1024);
  std::vector<float> midR(1024);
  synth.renderFrames(1024, mid.data(), midR.data());
  CHECK(synth.activeVoiceCount() == 1);

  // Release 完了 (>2400 sample) を待つ
  std::vector<float> tail(3000);
  std::vector<float> tailR(3000);
  synth.renderFrames(3000, tail.data(), tailR.data());
  CHECK(synth.activeVoiceCount() == 0);
}

TEST_CASE("Synth: retrigger during release re-attacks") {
  moire::Synth synth;
  synth.setSampleRate(48000.0);
  synth.setAttack(0.001);
  synth.setDecay(0.001);
  synth.setSustain(1.0);
  synth.setRelease(0.5);   // 長い release
  auto sine = moire::generate_sine_table(moire::kFrameSize);
  synth.loadWavetable(sine, 1);

  synth.noteOn(69, 100);
  std::vector<float> a(512);
  std::vector<float> aR(512);
  synth.renderFrames(512, a.data(), aR.data());  // sustain
  synth.noteOff(69);
  std::vector<float> b(2000);
  std::vector<float> bR(2000);
  synth.renderFrames(2000, b.data(), bR.data());  // release 中
  REQUIRE(synth.activeVoiceCount() == 1);

  synth.noteOn(69, 100);  // 同 note を release 中に再トリガ
  CHECK(synth.activeVoiceCount() == 1);  // voice 数は変わらず
  std::vector<float> c(2000);
  std::vector<float> cR(2000);
  synth.renderFrames(2000, c.data(), cR.data());
  // retrigger 後のサンプルが sustain 付近 (>0.5) に戻っていれば Attack を経たと判断できる。
  float peak = 0.0f;
  for (float s : c) peak = std::max(peak, std::abs(s));
  CHECK(peak > 0.5f);
}

TEST_CASE("Synth: setAttack longer attack delays peak amplitude") {
  moire::Synth synth;
  synth.setSampleRate(48000.0);
  synth.setAttack(0.05);    // 2400 sample で 0 → 1
  synth.setDecay(0.001);
  synth.setSustain(1.0);
  synth.setRelease(0.001);
  auto sine = moire::generate_sine_table(moire::kFrameSize);
  synth.loadWavetable(sine, 1);
  synth.noteOn(69, 100);

  // 最初の 256 sample のピーク振幅は attack の途中なので小さい
  std::vector<float> early(256);
  std::vector<float> earlyR(256);
  synth.renderFrames(256, early.data(), earlyR.data());
  float early_peak = 0.0f;
  for (float s : early) early_peak = std::max(early_peak, std::abs(s));
  CHECK(early_peak < 0.5f);

  // 4800 sample 進めて attack 完了後の sustain
  std::vector<float> late(4800);
  std::vector<float> lateR(4800);
  synth.renderFrames(4800, late.data(), lateR.data());
  float late_peak = 0.0f;
  for (float s : late) late_peak = std::max(late_peak, std::abs(s));
  // soft_clip(1.0) = tanh(1.0) ≈ 0.762。center pan (pan_l=1/sqrt(2)≈0.707) により
  // L チャンネルのピークは 0.762 * 0.707 ≈ 0.539 になるため閾値を 0.5 にする。
  CHECK(late_peak > 0.5f);
}

TEST_CASE("Synth: allNotesOff triggers release on all active voices") {
  moire::Synth synth;
  synth.setSampleRate(48000.0);
  synth.setAttack(0.001);
  synth.setDecay(0.001);
  synth.setSustain(1.0);
  synth.setRelease(0.01);  // 480 sample fade
  auto sine = moire::generate_sine_table(moire::kFrameSize);
  synth.loadWavetable(sine, 1);

  for (int midi = 60; midi < 64; ++midi) synth.noteOn(midi, 100);
  std::vector<float> warm(512);
  std::vector<float> warmR(512);
  synth.renderFrames(512, warm.data(), warmR.data());
  CHECK(synth.activeVoiceCount() == 4);

  synth.allNotesOff();
  std::vector<float> tail(2000);
  std::vector<float> tailR(2000);
  synth.renderFrames(2000, tail.data(), tailR.data());
  CHECK(synth.activeVoiceCount() == 0);
}

TEST_CASE("Synth steals oldest voice once all 24 voices are active") {
  moire::Synth synth;
  synth.setSampleRate(48000.0);
  std::vector<float> table(2048, 0.0f);
  synth.loadWavetable(table, 1);

  for (int i = 0; i < 24; ++i) {
    synth.noteOn(40 + i, 100);
  }
  CHECK(synth.activeVoiceCount() == 24);

  synth.noteOn(80, 100);
  CHECK(synth.activeVoiceCount() == 24);
}

TEST_CASE("noteOn with unison count 3 activates 3 voices for one note") {
  moire::Synth synth;
  synth.setSampleRate(48000.0);
  std::vector<float> table(2048, 0.0f);
  synth.loadWavetable(table, 1);
  synth.setUnisonCount(3);

  synth.noteOn(60, 100);
  CHECK(synth.activeVoiceCount() == 3);
}

TEST_CASE("noteOff releases all voices in a unison cluster") {
  moire::Synth synth;
  synth.setSampleRate(48000.0);
  synth.setRelease(0.0001);
  std::vector<float> table(2048, 0.0f);
  synth.loadWavetable(table, 1);
  synth.setUnisonCount(5);

  synth.noteOn(72, 100);
  CHECK(synth.activeVoiceCount() == 5);

  synth.noteOff(72);
  std::vector<float> out(64);
  std::vector<float> outR(64);
  for (int i = 0; i < 100; ++i) {
    synth.renderFrames(64, out.data(), outR.data());
  }
  CHECK(synth.activeVoiceCount() == 0);
}

TEST_CASE("unison cluster output is scaled by 1/sqrt(N) with zero detune") {
  moire::Synth synth;
  synth.setSampleRate(48000.0);
  std::vector<float> table(2048);
  // soft_clip の線形領域に収めるため振幅 0.3 に抑える
  for (size_t i = 0; i < table.size(); ++i) {
    table[i] = 0.3f * std::sin(2.0 * M_PI * i / table.size());
  }
  synth.loadWavetable(table, 1);
  synth.setUnisonDetuneCents(0.0);
  synth.setAttack(0.0001);
  synth.setRelease(0.0001);

  synth.setUnisonCount(1);
  synth.noteOn(69, 100);
  std::vector<float> out1(4800);
  std::vector<float> out1R(4800);
  synth.renderFrames(4800, out1.data(), out1R.data());
  float peak1 = 0.0f;
  for (float s : out1) peak1 = std::max(peak1, std::abs(s));
  synth.allNotesOff();
  for (int i = 0; i < 200; ++i) synth.renderFrames(out1.size(), out1.data(), out1R.data());

  synth.setUnisonCount(4);
  synth.noteOn(69, 100);
  std::vector<float> out4(4800);
  std::vector<float> out4R(4800);
  synth.renderFrames(4800, out4.data(), out4R.data());
  float peak4 = 0.0f;
  for (float s : out4) peak4 = std::max(peak4, std::abs(s));

  // 4 voice で cluster_gain = 1/sqrt(4) = 0.5 なので、ゼロデチューンでは
  // 4 voice が同位相で加算されピークは 4 * 0.3 * 0.5 = 0.6 ≈ peak1 * 2.0
  // 振幅 0.3 は tanh の線形領域 (tanh(0.6) ≈ 0.537) に収まる
  CHECK(peak4 == doctest::Approx(peak1 * 2.0f).epsilon(0.1));
}

TEST_CASE("noteOn retrigger keeps unison cluster size constant") {
  moire::Synth synth;
  synth.setSampleRate(48000.0);
  auto sine = moire::generate_sine_table(moire::kFrameSize);
  synth.loadWavetable(sine, 1);
  synth.setUnisonCount(4);

  synth.noteOn(60, 100);
  CHECK(synth.activeVoiceCount() == 4);

  synth.noteOn(60, 120);  // 同じノートの再トリガ。クラスタは再利用される。
  CHECK(synth.activeVoiceCount() == 4);
}

TEST_CASE("renderFrames output stays within [-1, 1] even with high voice count") {
  moire::Synth synth;
  synth.setSampleRate(48000.0);
  std::vector<float> table(2048);
  for (size_t i = 0; i < table.size(); ++i) {
    table[i] = std::sin(2.0 * M_PI * i / table.size());
  }
  synth.loadWavetable(table, 1);
  synth.setUnisonCount(7);
  synth.setUnisonDetuneCents(0.0);
  synth.setAttack(0.0001);
  for (int n = 0; n < 3; ++n) {
    synth.noteOn(60 + n * 4, 100);  // 3 notes × Unison 7 = 21 voices
  }
  std::vector<float> out(4800);
  std::vector<float> outR(4800);
  synth.renderFrames(4800, out.data(), outR.data());

  float peak = 0.0f;
  for (float s : out) peak = std::max(peak, std::abs(s));
  CHECK(peak <= 1.0f);
}

TEST_CASE("Synth filter LPF at low cutoff attenuates high pitch") {
  moire::Synth synth;
  synth.setSampleRate(48000.0);
  synth.setAttack(0.0001);
  synth.setRelease(1.0);
  auto sine = moire::generate_sine_table(moire::kFrameSize);
  synth.loadWavetable(sine, 1);

  synth.noteOn(96, 100);  // ~2093 Hz

  synth.setFilterCutoff(20000.0);
  std::vector<float> open(4800);
  std::vector<float> openR(4800);
  synth.renderFrames(4800, open.data(), openR.data());
  double open_rms = 0.0;
  for (float s : open) open_rms += static_cast<double>(s) * s;
  open_rms = std::sqrt(open_rms / open.size());

  synth.allNotesOff();
  for (int i = 0; i < 200; ++i) synth.renderFrames(open.size(), open.data(), openR.data());

  synth.setFilterCutoff(200.0);
  synth.noteOn(96, 100);
  std::vector<float> filtered(4800);
  std::vector<float> filteredR(4800);
  synth.renderFrames(4800, filtered.data(), filteredR.data());
  double filt_rms = 0.0;
  for (float s : filtered) filt_rms += static_cast<double>(s) * s;
  filt_rms = std::sqrt(filt_rms / filtered.size());

  CHECK(filt_rms < open_rms * 0.3);
}

TEST_CASE("Synth filter envelope modulates cutoff upward with positive depth") {
  // depth=+1 かつ base_cutoff が低い状態で noteOn すると、
  // フィルターエンベロープが Attack → Decay → Sustain と推移するにつれて
  // cutoff が上昇し、高周波成分が通るようになる。
  // 深さ 0 の場合より RMS が大きければ変調が効いていると判断する。
  moire::Synth synth;
  synth.setSampleRate(48000.0);
  auto sine = moire::generate_sine_table(moire::kFrameSize);
  synth.loadWavetable(sine, 1);

  synth.setAttack(0.0001);
  synth.setDecay(0.0001);
  synth.setSustain(1.0);
  synth.setRelease(1.0);

  // フィルターエンベロープは Attack 短め、Sustain=1 で開き放しにする
  synth.setFilterEnvAttack(0.01);   // 480 sample で peak
  synth.setFilterEnvDecay(0.0001);
  synth.setFilterEnvSustain(1.0);
  synth.setFilterEnvRelease(1.0);

  // base cutoff を 300 Hz に絞り、depth=+1 で最大 4 oct 開く
  synth.setFilterCutoff(300.0);

  // depth=0: エンベロープ変調なし → base_cutoff のまま
  synth.setFilterEnvDepth(0.0);
  synth.noteOn(96, 100);  // ~2093 Hz (cutoff 300 より高い)
  std::vector<float> buf_depth0(4800);
  std::vector<float> buf_depth0R(4800);
  synth.renderFrames(4800, buf_depth0.data(), buf_depth0R.data());
  double rms_depth0 = 0.0;
  for (float s : buf_depth0) rms_depth0 += static_cast<double>(s) * s;
  rms_depth0 = std::sqrt(rms_depth0 / buf_depth0.size());
  synth.allNotesOff();
  for (int i = 0; i < 300; ++i) synth.renderFrames(4800, buf_depth0.data(), buf_depth0R.data());

  // depth=+1: エンベロープが cutoff を開く → 高周波が通り RMS 増大
  synth.setFilterEnvDepth(1.0);
  synth.noteOn(96, 100);
  std::vector<float> buf_depth1(4800);
  std::vector<float> buf_depth1R(4800);
  synth.renderFrames(4800, buf_depth1.data(), buf_depth1R.data());
  double rms_depth1 = 0.0;
  for (float s : buf_depth1) rms_depth1 += static_cast<double>(s) * s;
  rms_depth1 = std::sqrt(rms_depth1 / buf_depth1.size());

  CHECK(rms_depth1 > rms_depth0 * 1.5);
}

TEST_CASE("Synth filter envelope depth=0 does not change cutoff") {
  // depth=0 のとき、フィルターエンベロープが動いても cutoff は変わらず
  // base_filter_cutoff_hz_ 相当の応答になる。
  moire::Synth synth;
  synth.setSampleRate(48000.0);
  auto sine = moire::generate_sine_table(moire::kFrameSize);
  synth.loadWavetable(sine, 1);

  synth.setAttack(0.0001);
  synth.setDecay(0.0001);
  synth.setSustain(1.0);
  synth.setRelease(1.0);
  synth.setFilterEnvAttack(0.0001);
  synth.setFilterEnvDecay(0.0001);
  synth.setFilterEnvSustain(1.0);
  synth.setFilterEnvRelease(1.0);
  synth.setFilterCutoff(300.0);
  synth.setFilterEnvDepth(0.0);

  synth.noteOn(96, 100);
  std::vector<float> buf(4800);
  std::vector<float> bufR(4800);
  synth.renderFrames(4800, buf.data(), bufR.data());
  double rms = 0.0;
  for (float s : buf) rms += static_cast<double>(s) * s;
  rms = std::sqrt(rms / buf.size());

  // 300 Hz LPF で 2093 Hz の正弦波を通せば RMS は大幅に減衰する
  CHECK(rms < 0.05);
}

TEST_CASE("Synth filter envelope negative depth closes filter") {
  // depth=-1 で noteOn すると、フィルターエンベロープが cutoff を下げる。
  // base_cutoff 開放 (20kHz) + depth=-1 → Attack 中に cutoff が下がり、
  // 高周波が減衰する (depth=0 の RMS より小さい)。
  moire::Synth synth;
  synth.setSampleRate(48000.0);
  auto sine = moire::generate_sine_table(moire::kFrameSize);
  synth.loadWavetable(sine, 1);

  synth.setAttack(0.0001);
  synth.setDecay(0.0001);
  synth.setSustain(1.0);
  synth.setRelease(1.0);

  synth.setFilterEnvAttack(0.001);
  synth.setFilterEnvDecay(0.0001);
  synth.setFilterEnvSustain(1.0);
  synth.setFilterEnvRelease(1.0);

  synth.setFilterCutoff(20000.0);

  // depth=0: フルオープン
  synth.setFilterEnvDepth(0.0);
  synth.noteOn(96, 100);
  std::vector<float> buf0(4800);
  std::vector<float> buf0R(4800);
  synth.renderFrames(4800, buf0.data(), buf0R.data());
  double rms0 = 0.0;
  for (float s : buf0) rms0 += static_cast<double>(s) * s;
  rms0 = std::sqrt(rms0 / buf0.size());
  synth.allNotesOff();
  for (int i = 0; i < 300; ++i) synth.renderFrames(4800, buf0.data(), buf0R.data());

  // depth=-1: Attack ピーク時に cutoff が大きく下がる → 減衰
  synth.setFilterEnvDepth(-1.0);
  synth.noteOn(96, 100);
  std::vector<float> buf1(4800);
  std::vector<float> buf1R(4800);
  synth.renderFrames(4800, buf1.data(), buf1R.data());
  double rms1 = 0.0;
  for (float s : buf1) rms1 += static_cast<double>(s) * s;
  rms1 = std::sqrt(rms1 / buf1.size());

  CHECK(rms1 < rms0 * 0.7);
}

TEST_CASE("Synth clamps unison count and detune setters") {
  moire::Synth synth;
  synth.setSampleRate(48000.0);

  synth.setUnisonCount(5);
  CHECK(synth.unisonCount() == 5);
  synth.setUnisonDetuneCents(15.0);
  CHECK(synth.unisonDetuneCents() == doctest::Approx(15.0));

  synth.setUnisonCount(0);
  CHECK(synth.unisonCount() == 1);
  synth.setUnisonCount(100);
  CHECK(synth.unisonCount() == static_cast<int>(moire::Synth::kMaxUnison));

  synth.setUnisonDetuneCents(-50.0);
  CHECK(synth.unisonDetuneCents() == doctest::Approx(0.0));
  synth.setUnisonDetuneCents(1000.0);
  CHECK(synth.unisonDetuneCents() == doctest::Approx(100.0));
}

TEST_CASE("LFO modulates volume when destination is Volume") {
  moire::Synth synth;
  synth.setSampleRate(48000.0);
  synth.setAttack(0.0001);
  synth.setRelease(1.0);
  auto sine = moire::generate_sine_table(moire::kFrameSize);
  synth.loadWavetable(sine, 1);
  synth.noteOn(69, 100);

  synth.setLfoRate(20.0);
  synth.setLfoWaveform(0);  // Sine
  synth.setLfoDepth(1.0);
  synth.setLfoDestination(3);  // Volume

  std::vector<float> out(4800);
  std::vector<float> outR(4800);
  synth.renderFrames(4800, out.data(), outR.data());

  float peak = 0.0f;
  float valley = 1e9f;
  for (std::size_t i = 100; i < out.size() - 100; ++i) {
    const float abs_s = std::abs(out[i]);
    peak = std::max(peak, abs_s);
    valley = std::min(valley, abs_s);
  }
  CHECK(peak > valley * 2.0f);
}

TEST_CASE("Synth clamps unison spread setter") {
  moire::Synth synth;
  synth.setUnisonSpread(-1.0);
  CHECK(synth.unisonSpread() == doctest::Approx(0.0));
  synth.setUnisonSpread(2.0);
  CHECK(synth.unisonSpread() == doctest::Approx(1.0));
}

TEST_CASE("Unison cluster with spread=1 distributes pan from -1 to +1") {
  // n=3, spread=1: voices at pan=-1, 0, +1.
  // With small detune, voices diverge in phase over time, so the asymmetric
  // weighting (outer voices are fully hard-panned, centre is centre) causes
  // the accumulated absolute difference between L and R to be non-trivial
  // after enough samples.
  moire::Synth synth;
  synth.setSampleRate(48000.0);
  synth.setAttack(0.0001);
  synth.setRelease(1.0);
  synth.setUnisonCount(3);
  synth.setUnisonDetuneCents(10.0);
  synth.setUnisonSpread(1.0);
  auto sine = moire::generate_sine_table(moire::kFrameSize);
  synth.loadWavetable(sine, 1);
  synth.noteOn(69, 100);

  // Compare with spread=0 (all voices at centre pan) — with detune the
  // individual voices diverge regardless, but panning should create an
  // additional L/R imbalance that doesn't exist at spread=0.
  std::vector<float> outL_spread(4800), outR_spread(4800);
  synth.renderFrames(4800, outL_spread.data(), outR_spread.data());

  double diff_spread = 0.0;
  for (std::size_t i = 0; i < outL_spread.size(); ++i) {
    diff_spread += std::abs(outL_spread[i] - outR_spread[i]);
  }

  // Reset and measure with spread=0
  moire::Synth synth2;
  synth2.setSampleRate(48000.0);
  synth2.setAttack(0.0001);
  synth2.setRelease(1.0);
  synth2.setUnisonCount(3);
  synth2.setUnisonDetuneCents(10.0);
  synth2.setUnisonSpread(0.0);
  synth2.loadWavetable(sine, 1);
  synth2.noteOn(69, 100);

  std::vector<float> outL_mono(4800), outR_mono(4800);
  synth2.renderFrames(4800, outL_mono.data(), outR_mono.data());

  double diff_mono = 0.0;
  for (std::size_t i = 0; i < outL_mono.size(); ++i) {
    diff_mono += std::abs(outL_mono[i] - outR_mono[i]);
  }

  // spread=0 should produce near-identical L/R; spread=1 should produce more difference
  CHECK(diff_spread > diff_mono * 10.0);
}

TEST_CASE("LFO Pan destination shifts L/R balance over time") {
  moire::Synth synth;
  synth.setSampleRate(48000.0);
  synth.setAttack(0.0001);
  synth.setRelease(1.0);
  auto sine = moire::generate_sine_table(moire::kFrameSize);
  synth.loadWavetable(sine, 1);
  synth.noteOn(69, 100);

  synth.setLfoRate(2.0);
  synth.setLfoWaveform(0);  // Sine
  synth.setLfoDepth(1.0);
  synth.setLfoDestination(5);  // Pan

  std::vector<float> outL(24000), outR(24000);
  synth.renderFrames(24000, outL.data(), outR.data());

  // L と R が時間的に異なる位相で動く: 差の二乗和が無視できない大きさ
  double diff_sq = 0.0;
  for (std::size_t i = 0; i < outL.size(); ++i) {
    const double d = static_cast<double>(outL[i] - outR[i]);
    diff_sq += d * d;
  }
  CHECK(diff_sq > 0.1);
}

TEST_CASE("Voice with default pan_position 0 sends equal signal to both channels") {
  moire::Synth synth;
  synth.setSampleRate(48000.0);
  synth.setAttack(0.0001);
  synth.setRelease(1.0);
  auto sine = moire::generate_sine_table(moire::kFrameSize);
  synth.loadWavetable(sine, 1);
  synth.noteOn(69, 100);

  std::vector<float> outL(1024), outR(1024);
  synth.renderFrames(1024, outL.data(), outR.data());

  for (std::size_t i = 0; i < outL.size(); ++i) {
    CHECK(outL[i] == doctest::Approx(outR[i]).epsilon(1e-6));
  }
}

TEST_CASE("Synth clamps multi-osc setters") {
  moire::Synth synth;
  synth.setOsc1Detune(-100.0);  CHECK(synth.osc1Detune() == doctest::Approx(-24.0));
  synth.setOsc1Detune(100.0);   CHECK(synth.osc1Detune() == doctest::Approx(24.0));
  synth.setOsc2Detune(-100.0);  CHECK(synth.osc2Detune() == doctest::Approx(-24.0));
  synth.setOsc2Detune(100.0);   CHECK(synth.osc2Detune() == doctest::Approx(24.0));
  synth.setOsc1Level(-1.0);     CHECK(synth.osc1Level() == doctest::Approx(0.0));
  synth.setOsc1Level(2.0);      CHECK(synth.osc1Level() == doctest::Approx(1.0));
  synth.setOsc2Level(-1.0);     CHECK(synth.osc2Level() == doctest::Approx(0.0));
  synth.setOsc2Level(2.0);      CHECK(synth.osc2Level() == doctest::Approx(1.0));
  synth.setOsc2Enabled(true);   CHECK(synth.osc2Enabled() == true);
  synth.setOsc2Enabled(false);  CHECK(synth.osc2Enabled() == false);
}

TEST_CASE("Osc 2 enabled adds second oscillator at detuned pitch") {
  moire::Synth synth;
  synth.setSampleRate(48000.0);
  synth.setAttack(0.0001);
  synth.setRelease(1.0);
  synth.setOsc1Level(1.0);
  synth.setOsc2Level(1.0);
  synth.setOsc2Detune(12.0);
  synth.setOsc2Enabled(true);
  auto sine = moire::generate_sine_table(moire::kFrameSize);
  synth.loadWavetable(sine, 1);
  synth.noteOn(69, 100);

  std::vector<float> outL(4800), outR(4800);
  synth.renderFrames(4800, outL.data(), outR.data());

  int crossings = 0;
  for (std::size_t i = 1; i < outL.size(); ++i) {
    if ((outL[i-1] < 0.0f) != (outL[i] < 0.0f)) ++crossings;
  }
  CHECK(crossings > 130);
}

TEST_CASE("Osc 2 disabled silences second oscillator") {
  moire::Synth synth;
  synth.setSampleRate(48000.0);
  synth.setAttack(0.0001);
  synth.setRelease(1.0);
  synth.setOsc1Level(1.0);
  synth.setOsc2Level(1.0);
  synth.setOsc2Detune(12.0);
  synth.setOsc2Enabled(false);
  auto sine = moire::generate_sine_table(moire::kFrameSize);
  synth.loadWavetable(sine, 1);
  synth.noteOn(69, 100);

  std::vector<float> outL(4800), outR(4800);
  synth.renderFrames(4800, outL.data(), outR.data());

  int crossings = 0;
  for (std::size_t i = 1; i < outL.size(); ++i) {
    if ((outL[i-1] < 0.0f) != (outL[i] < 0.0f)) ++crossings;
  }
  CHECK(crossings < 110);
  CHECK(crossings > 70);
}

TEST_CASE("Synth scope osc1 trace is non-zero while note plays") {
  moire::Synth synth;
  synth.setSampleRate(48000.0);
  synth.setAttack(0.0001);
  synth.setRelease(1.0);
  auto sine = moire::generate_sine_table(moire::kFrameSize);
  synth.loadWavetable(sine, 1);
  synth.noteOn(69, 100);

  std::vector<float> outL(1024), outR(1024);
  synth.renderFrames(1024, outL.data(), outR.data());

  std::vector<float> osc1(moire::ScopeCapture::kBufferSize);
  CHECK(synth.copyScopeSamples(moire::ScopeTraceId::Osc1, osc1));

  float peak = 0.0f;
  for (float v : osc1) peak = std::max(peak, std::fabs(v));
  CHECK(peak > 0.01f);
}

TEST_CASE("Synth scope osc2 trace is zero when osc2 disabled") {
  moire::Synth synth;
  synth.setSampleRate(48000.0);
  synth.setAttack(0.0001);
  synth.setRelease(1.0);
  synth.setOsc2Enabled(false);
  auto sine = moire::generate_sine_table(moire::kFrameSize);
  synth.loadWavetable(sine, 1);
  synth.noteOn(69, 100);

  std::vector<float> outL(1024), outR(1024);
  synth.renderFrames(1024, outL.data(), outR.data());

  std::vector<float> osc2(moire::ScopeCapture::kBufferSize);
  CHECK(synth.copyScopeSamples(moire::ScopeTraceId::Osc2, osc2));
  for (float v : osc2) {
    CHECK(v == doctest::Approx(0.0f));
  }
}

TEST_CASE("Synth scope output traces match rendered stereo bus") {
  moire::Synth synth;
  synth.setSampleRate(48000.0);
  synth.setAttack(0.0001);
  synth.setRelease(1.0);
  auto sine = moire::generate_sine_table(moire::kFrameSize);
  synth.loadWavetable(sine, 1);
  synth.noteOn(69, 100);

  std::vector<float> outL(512), outR(512);
  synth.renderFrames(512, outL.data(), outR.data());

  std::vector<float> scopeL(moire::ScopeCapture::kBufferSize);
  std::vector<float> scopeR(moire::ScopeCapture::kBufferSize);
  CHECK(synth.copyScopeSamples(moire::ScopeTraceId::OutL, scopeL));
  CHECK(synth.copyScopeSamples(moire::ScopeTraceId::OutR, scopeR));

  CHECK(scopeL.back() == doctest::Approx(outL.back()).epsilon(1e-5f));
  CHECK(scopeR.back() == doctest::Approx(outR.back()).epsilon(1e-5f));
}

TEST_CASE("Synth: noteOn retriggers LFO when loopback enabled") {
  auto renderAfterPreroll = [](bool loopback) {
    moire::Synth synth;
    synth.setSampleRate(48000.0);
    auto sine = moire::generate_sine_table(moire::kFrameSize);
    synth.loadWavetable(sine, 1);  // 音源がないと無音になり差分が出ない
    const float xs[] = {0.0f, 1.0f};
    const float ys[] = {0.0f, 1.0f};  // ramp: 位相に依存
    synth.setLfoCustomCurvePoints(xs, ys, 2);
    synth.setLfoRate(7.0);          // フリーラン
    synth.setLfoDepth(1.0);
    synth.setLfoDestination(2);     // Cutoff
    synth.setLfoLoopback(loopback, 0.0, 1.0);
    std::vector<float> jl(20000), jr(20000);
    synth.renderFrames(20000, jl.data(), jr.data());  // 無音中に LFO 位相を進める
    synth.noteOn(69, 100);
    std::vector<float> l(256), r(256);
    synth.renderFrames(256, l.data(), r.data());
    return l;
  };
  const auto off = renderAfterPreroll(false);
  const auto on = renderAfterPreroll(true);
  double diff = 0.0;
  for (std::size_t i = 0; i < off.size(); ++i) diff += std::abs(off[i] - on[i]);
  CHECK(diff > 1e-3);  // 再トリガで cutoff 軌道が変わり開始音が変わる
}

TEST_CASE("Synth: loopback custom curve renders finite non-silent audio") {
  moire::Synth synth;
  synth.setSampleRate(48000.0);
  auto sine = moire::generate_sine_table(moire::kFrameSize);
  synth.loadWavetable(sine, 1);  // 音源を用意
  const float xs[] = {0.0f, 0.12f, 0.25f, 0.38f, 0.5f, 0.62f, 0.75f, 0.88f, 1.0f};
  const float ys[] = {0.0f, 1.0f, 0.3f, 0.9f, 0.2f, 0.85f, 0.15f, 0.8f, 0.1f};
  synth.setLfoCustomCurvePoints(xs, ys, 9);
  synth.setLfoLoopback(true, 0.75, 1.0);
  synth.setLfoDepth(0.6);
  synth.setLfoDestination(2);  // Cutoff
  synth.setFilterCutoff(500.0);
  synth.noteOn(45, 110);
  const std::size_t n = 96000;  // 2 秒
  std::vector<float> l(n), r(n);
  synth.renderFrames(static_cast<std::uint32_t>(n), l.data(), r.data());
  double energy = 0.0;
  for (std::size_t i = 0; i < n; ++i) {
    CHECK(std::isfinite(l[i]));
    energy += static_cast<double>(l[i]) * l[i];
  }
  CHECK(energy > 0.0);  // 非無音
}

TEST_CASE("Synth: osc3 enabled changes output") {
  auto render = [](bool osc3) {
    moire::Synth synth;
    synth.setSampleRate(48000.0);
    auto sine = moire::generate_sine_table(moire::kFrameSize);
    synth.loadWavetable(sine, 1);
    synth.setOsc3Enabled(osc3);
    synth.setOsc3Level(1.0);
    synth.setOsc3Detune(7.0);
    synth.noteOn(57, 100);
    std::vector<float> l(2048), r(2048);
    synth.renderFrames(2048, l.data(), r.data());
    return l;
  };
  const auto off = render(false);
  const auto on = render(true);
  double diff = 0.0;
  for (std::size_t i = 0; i < off.size(); ++i) diff += std::abs(off[i] - on[i]);
  CHECK(diff > 1e-3);
}

TEST_CASE("Synth: noise level changes output") {
  auto render = [](double noise) {
    moire::Synth synth;
    synth.setSampleRate(48000.0);
    auto sine = moire::generate_sine_table(moire::kFrameSize);
    synth.loadWavetable(sine, 1);
    synth.setNoiseLevel(noise);
    synth.noteOn(57, 100);
    std::vector<float> l(2048), r(2048);
    synth.renderFrames(2048, l.data(), r.data());
    return l;
  };
  const auto dry = render(0.0);
  const auto noisy = render(0.5);
  double diff = 0.0;
  for (std::size_t i = 0; i < dry.size(); ++i) diff += std::abs(dry[i] - noisy[i]);
  CHECK(diff > 1e-3);
}

TEST_CASE("Synth: sub level changes output") {
  auto render = [](double sub) {
    moire::Synth synth;
    synth.setSampleRate(48000.0);
    auto sine = moire::generate_sine_table(moire::kFrameSize);
    synth.loadWavetable(sine, 1);
    synth.setSubLevel(sub);
    synth.setSubWaveform(0);  // Sine
    synth.noteOn(57, 100);
    std::vector<float> l(2048), r(2048);
    synth.renderFrames(2048, l.data(), r.data());
    return l;
  };
  const auto dry = render(0.0);
  const auto withSub = render(0.6);
  double diff = 0.0;
  for (std::size_t i = 0; i < dry.size(); ++i) diff += std::abs(dry[i] - withSub[i]);
  CHECK(diff > 1e-3);
}

TEST_CASE("Synth: all generators render finite non-silent audio") {
  moire::Synth synth;
  synth.setSampleRate(48000.0);
  auto sine = moire::generate_sine_table(moire::kFrameSize);
  synth.loadWavetable(sine, 1);
  synth.setOsc2Enabled(true); synth.setOsc2Level(0.5);
  synth.setOsc3Enabled(true); synth.setOsc3Level(0.5); synth.setOsc3Detune(12.0);
  synth.setNoiseLevel(0.2);
  synth.setSubLevel(0.5); synth.setSubWaveform(1);
  synth.noteOn(45, 110);
  const std::size_t n = 96000;
  std::vector<float> l(n), r(n);
  synth.renderFrames(static_cast<std::uint32_t>(n), l.data(), r.data());
  double energy = 0.0;
  for (std::size_t i = 0; i < n; ++i) { CHECK(std::isfinite(l[i])); energy += l[i] * l[i]; }
  CHECK(energy > 0.0);
}

TEST_CASE("Synth: mod slot Lfo->Osc3Warp modulates output") {
  auto render = [](bool route) {
    moire::Synth synth;
    synth.setSampleRate(48000.0);
    auto sine = moire::generate_sine_table(moire::kFrameSize);
    synth.loadWavetable(sine, 1);
    synth.setOsc3Enabled(true); synth.setOsc3Level(1.0);
    synth.setLfoRate(5.0);
    synth.setLfoPolarity(1);  // unipolar
    if (route) synth.setModSlot(0, 1, 10, 0.8);  // Lfo -> Osc3Warp
    synth.noteOn(57, 100);
    std::vector<float> l(2048), r(2048);
    synth.renderFrames(2048, l.data(), r.data());
    return l;
  };
  const auto noMod = render(false);
  const auto warpMod = render(true);
  double diff = 0.0;
  for (std::size_t i = 0; i < noMod.size(); ++i) diff += std::abs(noMod[i] - warpMod[i]);
  CHECK(diff > 1e-3);
}

TEST_CASE("Synth: mod slot Lfo->Osc3Sync modulates output") {
  auto render = [](bool route) {
    moire::Synth synth;
    synth.setSampleRate(48000.0);
    auto sine = moire::generate_sine_table(moire::kFrameSize);
    synth.loadWavetable(sine, 1);
    synth.setOsc3Enabled(true); synth.setOsc3Level(1.0);
    synth.setLfoRate(5.0);
    synth.setLfoPolarity(1);
    if (route) synth.setModSlot(0, 1, 11, 0.8);  // Lfo -> Osc3Sync
    synth.noteOn(57, 100);
    std::vector<float> l(2048), r(2048);
    synth.renderFrames(2048, l.data(), r.data());
    return l;
  };
  const auto noMod = render(false);
  const auto syncMod = render(true);
  double diff = 0.0;
  for (std::size_t i = 0; i < noMod.size(); ++i) diff += std::abs(noMod[i] - syncMod[i]);
  CHECK(diff > 1e-3);
}
