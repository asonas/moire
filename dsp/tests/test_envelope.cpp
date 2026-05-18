#include <doctest/doctest.h>
#include <moire/envelope.hpp>

#include <cmath>

namespace {

// `iterations` 回 tick して最後の level を返す。
float run(moire::Envelope& env, int iterations) {
  float last = 0.0f;
  for (int i = 0; i < iterations; ++i) last = env.tick();
  return last;
}

}  // namespace

TEST_CASE("Envelope: default state is Idle and outputs zero") {
  moire::Envelope env;
  env.setSampleRate(48000.0);
  for (int i = 0; i < 100; ++i) {
    CHECK(env.tick() == 0.0f);
  }
  CHECK(env.isIdle());
}

TEST_CASE("Envelope: noteOn reaches 1.0 after attack and decays to sustain") {
  moire::Envelope env;
  env.setSampleRate(48000.0);
  env.setAttackSeconds(0.01);   // 480 samples
  env.setDecaySeconds(0.02);    // 960 samples
  env.setSustainLevel(0.5);
  env.setReleaseSeconds(0.01);
  env.noteOn();

  // 480 tick ぎりぎりで attack 終了、もう少し回せば確実に 1.0
  const float at_attack_end = run(env, 500);
  CHECK(at_attack_end >= 0.99f);

  // さらに 960 tick で decay → sustain (0.5)
  const float at_sustain = run(env, 1000);
  CHECK(at_sustain == doctest::Approx(0.5).epsilon(1e-2));
  CHECK(!env.isIdle());

  // hold at sustain
  const float still_sustain = run(env, 1000);
  CHECK(still_sustain == doctest::Approx(0.5).epsilon(1e-2));
}

TEST_CASE("Envelope: noteOff triggers release to zero") {
  moire::Envelope env;
  env.setSampleRate(48000.0);
  env.setAttackSeconds(0.001);
  env.setDecaySeconds(0.001);
  env.setSustainLevel(1.0);
  env.setReleaseSeconds(0.01);  // 480 samples
  env.noteOn();
  // sustain に到達するまで進める
  run(env, 200);

  env.noteOff();
  const float after_release = run(env, 600);
  CHECK(after_release == doctest::Approx(0.0f).epsilon(1e-3));
  CHECK(env.isIdle());
}

TEST_CASE("Envelope: noteOn during Release re-triggers Attack") {
  moire::Envelope env;
  env.setSampleRate(48000.0);
  env.setAttackSeconds(0.01);
  env.setDecaySeconds(0.001);
  env.setSustainLevel(1.0);
  env.setReleaseSeconds(0.5);   // ゆっくり release
  env.noteOn();
  run(env, 500);                // sustain 到達

  env.noteOff();
  const float mid_release = run(env, 100);
  REQUIRE(mid_release < 1.0f);  // release 中

  env.noteOn();
  const float after_retrigger = run(env, 500);
  CHECK(after_retrigger >= 0.99f);  // Attack を経て再び 1.0 付近
  CHECK(!env.isIdle());
}

TEST_CASE("Envelope: noteOff while still in Attack still reaches Idle eventually") {
  moire::Envelope env;
  env.setSampleRate(48000.0);
  env.setAttackSeconds(0.5);   // 長い attack
  env.setDecaySeconds(0.01);
  env.setSustainLevel(0.5);
  env.setReleaseSeconds(0.01); // 短い release
  env.noteOn();
  run(env, 100);  // Attack の途中
  env.noteOff();

  const float after = run(env, 600);
  CHECK(after == doctest::Approx(0.0f).epsilon(1e-3));
  CHECK(env.isIdle());
}

TEST_CASE("latest event wins when noteOff then noteOn in same block") {
  moire::Envelope env;
  env.setSampleRate(48000.0);
  env.setAttackSeconds(0.001);
  env.setDecaySeconds(0.001);
  env.setReleaseSeconds(0.001);

  env.noteOn();
  for (int i = 0; i < 200; ++i) env.tick();
  REQUIRE(env.stage() == moire::Envelope::Stage::Sustain);

  env.noteOff();
  env.noteOn();
  env.tick();
  CHECK(env.stage() == moire::Envelope::Stage::Attack);
}

TEST_CASE("latest event wins when noteOn then noteOff in same block") {
  moire::Envelope env;
  env.setSampleRate(48000.0);
  env.setAttackSeconds(0.001);
  env.setDecaySeconds(0.001);
  env.setReleaseSeconds(0.001);

  env.noteOn();
  for (int i = 0; i < 200; ++i) env.tick();

  env.noteOn();
  env.noteOff();
  env.tick();
  CHECK(env.stage() == moire::Envelope::Stage::Release);
}

TEST_CASE("sustain level changes while in Sustain stage are reflected live") {
  moire::Envelope env;
  env.setSampleRate(48000.0);
  env.setAttackSeconds(0.001);
  env.setDecaySeconds(0.001);
  env.setSustainLevel(0.5);
  env.setReleaseSeconds(0.001);

  env.noteOn();
  for (int i = 0; i < 200; ++i) env.tick();
  REQUIRE(env.stage() == moire::Envelope::Stage::Sustain);
  CHECK(env.tick() == doctest::Approx(0.5).epsilon(1e-6));

  env.setSustainLevel(0.2);
  CHECK(env.tick() == doctest::Approx(0.2).epsilon(1e-6));
}

TEST_CASE("retrigger keeps current level instead of snapping to zero") {
  moire::Envelope env;
  env.setSampleRate(48000.0);
  env.setAttackSeconds(0.01);
  env.setDecaySeconds(0.001);
  env.setSustainLevel(0.7);
  env.setReleaseSeconds(0.5);

  env.noteOn();
  for (int i = 0; i < 800; ++i) env.tick();
  REQUIRE(env.stage() == moire::Envelope::Stage::Sustain);

  // Sustain 中にリトリガ。次の tick() で Attack に入るが、level は 0 にスナップせず
  // 現在の 0.7 から滑らかに 1.0 へ上昇するべき。
  env.noteOn();
  const float first_sample = env.tick();
  CHECK(first_sample >= 0.7f);  // 0 に落ちていない
  CHECK(env.stage() == moire::Envelope::Stage::Attack);
}
