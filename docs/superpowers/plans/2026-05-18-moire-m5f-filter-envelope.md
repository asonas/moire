# M5f Filter Envelope Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Per-voice filter envelope (cutoff にもう 1 本の ADSR を掛けるモジュレーション)。Depth スライダーで -1 から +1 まで、±4 octave のレンジで cutoff を変調する。同時に ContentView を 2 列レイアウトに refactor し、UI が縦に伸び続ける問題を解消する。

**Architecture:** 既存 `moire::Envelope` を再利用し、`VoiceSlot` に `Envelope filter_env` を追加する。`Synth` に基準 cutoff (`base_filter_cutoff_hz_`) と env depth (`filter_env_depth_`) を atomic で持たせ、`renderFrames` で毎サンプル `modulated_cutoff = base * 2^(depth * env_mod * 4.0)` を計算して `Filter::process(input, cutoff_hz)` の新 overload に渡す。Amp envelope と filter envelope は同じ `noteOn` / `noteOff` で同時にトリガする。

**Tech Stack:** C++20 / CMake / doctest、`std::atomic`、`std::pow`、SwiftUI、Obj-C++ ブリッジ。

**Resolved decisions:**
- Mod depth 単位: ±4 octave (`base * 2^(depth * env * 4)`)
- UI: 独立 Filter Env GroupBox + ContentView を 2 列レイアウトに refactor
- Filter env はリリース時間も持つ (noteOff で release stage に入る)
- Filter envelope class は新規に作らず既存 `moire::Envelope` を再利用

---

## Task 1: `Filter::process(input, cutoff_hz)` overload を追加

**Files:**
- Modify: `dsp/include/moire/filter.hpp`
- Modify: `dsp/src/filter.cpp`
- Modify: `dsp/tests/test_filter.cpp`

### 1a (Structural): cutoff_hz を引数で受け取れる overload を追加

- [ ] **Step 1: `filter.hpp` に overload 宣言を追加**

既存の `process(float input)` に並べて:

```cpp
// RT thread。cutoff を明示的に渡す版。env モジュレーション用。Q と Type は内部 atomic を使う。
float process(float input, double cutoff_hz) noexcept;
```

- [ ] **Step 2: `filter.cpp` に実装を追加**

既存の `process(float input)` を以下に書き換え（共通計算を private helper に切り出す形が綺麗だが、まずは複製で OK）:

```cpp
float Filter::process(float input) noexcept {
  const double cutoff = cutoff_hz_.load(std::memory_order_relaxed);
  return process(input, cutoff);
}

float Filter::process(float input, double cutoff_hz) noexcept {
  const double q = resonance_.load(std::memory_order_relaxed);
  const Type type = type_.load(std::memory_order_relaxed);

  // クランプは呼び出し元で済んでいる前提だが、防衛的に: clamped cutoff を必ず使う。
  const double cutoff = std::clamp(cutoff_hz, 20.0, 20000.0);
  const double g = std::tan(kPi * cutoff / sample_rate_);
  const double k = 1.0 / q;
  const double a1 = 1.0 / (1.0 + g * (g + k));
  const double a2 = g * a1;
  const double a3 = g * a2;

  const double in_d = static_cast<double>(input);
  const double v3 = in_d - static_cast<double>(ic2eq_);
  const double v1 = a1 * static_cast<double>(ic1eq_) + a2 * v3;
  const double v2 = static_cast<double>(ic2eq_) + a2 * static_cast<double>(ic1eq_) + a3 * v3;
  ic1eq_ = static_cast<float>(2.0 * v1 - static_cast<double>(ic1eq_));
  ic2eq_ = static_cast<float>(2.0 * v2 - static_cast<double>(ic2eq_));

  switch (type) {
    case Type::LPF: return static_cast<float>(v2);
    case Type::BPF: return static_cast<float>(v1);
    case Type::HPF: return static_cast<float>(in_d - k * v1 - v2);
  }
  return input;
}
```

`<algorithm>` の `std::clamp` は既に include 済み。

- [ ] **Step 3: テスト追加（`test_filter.cpp`）**

```cpp
TEST_CASE("Filter process with explicit cutoff matches internal atomic version") {
  moire::Filter f;
  f.setSampleRate(kSampleRate);
  f.setType(moire::Filter::Type::LPF);
  f.setResonance(0.707);
  f.setCutoffHz(1000.0);

  auto sig = generate_sine(500.0, 1024);

  moire::Filter g_filter;
  g_filter.setSampleRate(kSampleRate);
  g_filter.setType(moire::Filter::Type::LPF);
  g_filter.setResonance(0.707);
  // g_filter には setCutoffHz しない。process(input, 1000.0) を直接呼ぶ。

  for (std::size_t i = 0; i < sig.size(); ++i) {
    const float a = f.process(sig[i]);
    const float b = g_filter.process(sig[i], 1000.0);
    CHECK(a == doctest::Approx(b).epsilon(1e-6));
  }
}

TEST_CASE("Filter process with cutoff override clamps out-of-range values") {
  moire::Filter f;
  f.setSampleRate(kSampleRate);
  f.setType(moire::Filter::Type::LPF);
  f.setResonance(0.707);

  // cutoff=0 (clamp to 20) で過剰減衰、cutoff=50000 (clamp to 20000) でほぼ通る
  auto sig = generate_sine(1000.0, 4800);
  std::vector<float> low_clamp(sig.size());
  std::vector<float> high_clamp(sig.size());
  for (std::size_t i = 0; i < sig.size(); ++i) low_clamp[i] = f.process(sig[i], 0.0);
  f.reset();
  for (std::size_t i = 0; i < sig.size(); ++i) high_clamp[i] = f.process(sig[i], 100000.0);

  CHECK(rms(low_clamp) < rms(high_clamp));
}
```

- [ ] **Step 4: Build & test**

Run: `mise run test`
Expected: 全テスト PASS。

- [ ] **Step 5: Commit (structural — overload 追加、振る舞いは変わらず)**

```bash
git add dsp/include/moire/filter.hpp dsp/src/filter.cpp dsp/tests/test_filter.cpp
git ai-commit
```

Commit message hint: structural — add Filter::process overload that accepts explicit cutoff_hz.

---

## Task 2: VoiceSlot に filter_env を追加 + Synth 側のパラメータと setter

**Files:**
- Modify: `dsp/include/moire/synth.hpp`
- Modify: `dsp/src/synth.cpp`
- Modify: `dsp/tests/test_synth.cpp`

### 2a (Structural): フィールドと setter 追加

- [ ] **Step 1: `synth.hpp` に変更**

`VoiceSlot` に追加:

```cpp
Envelope filter_env;
```

`Synth` private に追加:

```cpp
std::atomic<double> base_filter_cutoff_hz_{20000.0};
std::atomic<double> filter_env_depth_{0.0};
```

public setter 宣言（既存の Filter setter の隣）:

```cpp
// Filter envelope (main thread)。Amp envelope と独立に Attack/Decay/Sustain/Release を持つ。
void setFilterEnvAttack(double seconds) noexcept;
void setFilterEnvDecay(double seconds) noexcept;
void setFilterEnvSustain(double level) noexcept;
void setFilterEnvRelease(double seconds) noexcept;

// Filter envelope の cutoff へのモジュレーション深さ [-1, +1]。±4 octave。
void setFilterEnvDepth(double depth) noexcept;
```

- [ ] **Step 2: `synth.cpp` を編集**

ctor と setSampleRate のループに filter_env も含める:

```cpp
slot.filter_env.setSampleRate(sample_rate_);
```

既存の `setFilterCutoff` を書き換え（base atomic も更新する）:

```cpp
void Synth::setFilterCutoff(double hz) noexcept {
  base_filter_cutoff_hz_.store(std::clamp(hz, 20.0, 20000.0), std::memory_order_relaxed);
  for (auto& slot : voices_) slot.filter.setCutoffHz(hz);
}
```

新規 setter:

```cpp
void Synth::setFilterEnvAttack(double seconds) noexcept {
  for (auto& slot : voices_) slot.filter_env.setAttackSeconds(seconds);
}

void Synth::setFilterEnvDecay(double seconds) noexcept {
  for (auto& slot : voices_) slot.filter_env.setDecaySeconds(seconds);
}

void Synth::setFilterEnvSustain(double level) noexcept {
  for (auto& slot : voices_) slot.filter_env.setSustainLevel(level);
}

void Synth::setFilterEnvRelease(double seconds) noexcept {
  for (auto& slot : voices_) slot.filter_env.setReleaseSeconds(seconds);
}

void Synth::setFilterEnvDepth(double depth) noexcept {
  filter_env_depth_.store(std::clamp(depth, -1.0, 1.0), std::memory_order_relaxed);
}
```

- [ ] **Step 3: noteOn / noteOff / allNotesOff で filter_env もトリガ**

`noteOn` のリトリガパス内で `slot.envelope.noteOn();` の隣に:

```cpp
slot.filter_env.noteOn();
```

新規クラスタ割り当てパス内、`slot.envelope.noteOn();` の隣に同じく `slot.filter_env.noteOn();` を追加。

`noteOff` 内のラムダで `slot.envelope.noteOff();` の後に:

```cpp
slot.filter_env.noteOff();
```

`allNotesOff` 内も同様。

- [ ] **Step 4: Build & test**

Run: `mise run test`
Expected: 全テスト PASS。filter_env は tick されていないので既存挙動に変化なし。

- [ ] **Step 5: Structural commit**

```bash
git add dsp/include/moire/synth.hpp dsp/src/synth.cpp
git ai-commit
```

Commit message hint: structural — add per-voice filter envelope plumbing and Synth-level base cutoff / depth.

### 2b (Behavioral): renderFrames で env-modulated cutoff を計算

- [ ] **Step 6: filter env が音を変えるテストを追加（Red）**

`test_synth.cpp` 末尾に追加:

```cpp
TEST_CASE("Filter envelope modulates cutoff when depth is non-zero") {
  moire::Synth synth;
  synth.setSampleRate(48000.0);
  synth.setAttack(0.0001);
  synth.setRelease(1.0);
  synth.setFilterCutoff(200.0);        // base 低め
  synth.setFilterEnvAttack(0.0001);    // 即座に env=1.0
  synth.setFilterEnvDecay(0.001);
  synth.setFilterEnvSustain(1.0);
  synth.setFilterEnvRelease(1.0);
  auto sine = moire::generate_sine_table(moire::kFrameSize);
  synth.loadWavetable(sine, 1);

  // Depth 0: env が立ち上がっても cutoff は 200Hz のまま → 高音は減衰
  synth.setFilterEnvDepth(0.0);
  synth.noteOn(96, 100);
  std::vector<float> no_mod(4800);
  synth.renderFrames(4800, no_mod.data());
  double no_mod_rms = 0.0;
  for (float s : no_mod) no_mod_rms += static_cast<double>(s) * s;
  no_mod_rms = std::sqrt(no_mod_rms / no_mod.size());
  synth.allNotesOff();
  for (int i = 0; i < 200; ++i) synth.renderFrames(no_mod.size(), no_mod.data());

  // Depth +1: env=1 で cutoff が +4 octave 上がる → 200 * 16 = 3200Hz → 高音通る
  synth.setFilterEnvDepth(1.0);
  synth.noteOn(96, 100);
  std::vector<float> with_mod(4800);
  synth.renderFrames(4800, with_mod.data());
  double with_mod_rms = 0.0;
  for (float s : with_mod) with_mod_rms += static_cast<double>(s) * s;
  with_mod_rms = std::sqrt(with_mod_rms / with_mod.size());

  CHECK(with_mod_rms > no_mod_rms * 2.0);  // env mod で出力が明確に大きくなる
}
```

Run: `mise run test`
Expected: FAIL（renderFrames がまだ filter env を適用していない）。

- [ ] **Step 7: `renderFrames` を書き換え**

`<cmath>` は既に include 済み。

```cpp
void Synth::renderFrames(std::uint32_t frameCount, float* out) noexcept {
  const double base_cutoff = base_filter_cutoff_hz_.load(std::memory_order_relaxed);
  const double depth = filter_env_depth_.load(std::memory_order_relaxed);
  constexpr double kOctaveRange = 4.0;

  for (std::uint32_t i = 0; i < frameCount; ++i) {
    float sum = 0.0f;
    for (auto& slot : voices_) {
      if (!slot.active.load(std::memory_order_acquire)) continue;
      const float env_level = slot.envelope.tick();
      const float filter_env_level = slot.filter_env.tick();
      const float raw = slot.voice.processSample(store_) * env_level * slot.cluster_gain;

      const double modulated_cutoff = base_cutoff * std::pow(2.0, depth * filter_env_level * kOctaveRange);
      sum += slot.filter.process(raw, modulated_cutoff);

      if (slot.envelope.isIdle()) {
        slot.active.store(false, std::memory_order_release);
      }
    }
    out[i] = soft_clip(sum);
  }
}
```

- [ ] **Step 8: テスト再実行**

Run: `mise run test`
Expected: 新規テスト PASS、既存 70 件も全 green。

- [ ] **Step 9: Behavioral commit**

```bash
git add dsp/src/synth.cpp dsp/tests/test_synth.cpp
git ai-commit
```

Commit message hint: behavioral — apply filter envelope modulation to per-sample cutoff in renderFrames.

---

## Task 3: iOS ブリッジ + UI (2 列レイアウト + Filter Env GroupBox)

**Files:**
- Modify: `ios/Moire/Bridging/MoireDSPKernel.h`
- Modify: `ios/Moire/Bridging/MoireDSPKernel.mm`
- Modify: `ios/Moire/AudioEngine.swift`
- Modify: `ios/Moire/ContentView.swift`

### 3a: ブリッジに setter を追加

- [ ] **Step 1: `MoireDSPKernel.h` に宣言**

```objective-c
// Filter envelope (main thread)。
- (void)setFilterEnvAttack:(double)seconds NS_SWIFT_NAME(setFilterEnvAttack(_:));
- (void)setFilterEnvDecay:(double)seconds NS_SWIFT_NAME(setFilterEnvDecay(_:));
- (void)setFilterEnvSustain:(double)level NS_SWIFT_NAME(setFilterEnvSustain(_:));
- (void)setFilterEnvRelease:(double)seconds NS_SWIFT_NAME(setFilterEnvRelease(_:));
- (void)setFilterEnvDepth:(double)depth NS_SWIFT_NAME(setFilterEnvDepth(_:));
```

- [ ] **Step 2: `MoireDSPKernel.mm` に実装**

```objective-c
- (void)setFilterEnvAttack:(double)seconds { _synth->setFilterEnvAttack(seconds); }
- (void)setFilterEnvDecay:(double)seconds { _synth->setFilterEnvDecay(seconds); }
- (void)setFilterEnvSustain:(double)level { _synth->setFilterEnvSustain(level); }
- (void)setFilterEnvRelease:(double)seconds { _synth->setFilterEnvRelease(seconds); }
- (void)setFilterEnvDepth:(double)depth { _synth->setFilterEnvDepth(depth); }
```

- [ ] **Step 3: `AudioEngine.swift` に Swift wrapper + init defaults**

```swift
func setFilterEnvAttack(_ seconds: Double) { kernel.setFilterEnvAttack(seconds) }
func setFilterEnvDecay(_ seconds: Double) { kernel.setFilterEnvDecay(seconds) }
func setFilterEnvSustain(_ level: Double) { kernel.setFilterEnvSustain(level) }
func setFilterEnvRelease(_ seconds: Double) { kernel.setFilterEnvRelease(seconds) }
func setFilterEnvDepth(_ depth: Double) { kernel.setFilterEnvDepth(depth) }
```

init で defaults (amp ADSR と同じ A=0.005 / D=0.1 / S=0.7 / R=0.2、depth=0):

```swift
self.kernel.setFilterEnvAttack(0.005)
self.kernel.setFilterEnvDecay(0.1)
self.kernel.setFilterEnvSustain(0.7)
self.kernel.setFilterEnvRelease(0.2)
self.kernel.setFilterEnvDepth(0.0)
```

- [ ] **Step 4: iOS ビルド確認**

Run: `mise run ios-build`
Expected: ビルド成功、warning なし。

- [ ] **Step 5: ブリッジ commit**

```bash
git add ios/Moire/Bridging/MoireDSPKernel.h ios/Moire/Bridging/MoireDSPKernel.mm ios/Moire/AudioEngine.swift
git ai-commit
```

Commit message hint: behavioral — wire filter envelope setters from Swift through to the DSP kernel.

### 3b: ContentView を 2 列レイアウトに refactor + Filter Env GroupBox 追加

- [ ] **Step 6: `ContentView.swift` の構造を 2 列対応に refactor**

現状の `var body: some View { VStack(spacing: 24) { ... GroupBox(ADSR) ... GroupBox(Unison) ... GroupBox(Filter) ... } }` を以下のように変更:

- ヘッダ部 (MIDI status, wavetable picker, frame position 等) は単一カラムで上に残す
- 4 つの GroupBox (ADSR, Unison, Filter, Filter Env) を 2 列に並べる
- iOS 16+ の `Grid` または `LazyVGrid` を使う

例: `LazyVGrid` ベースの実装。`@State` に `filterEnv*` 群を追加:

```swift
@State private var filterEnvAttack: Double = 0.005
@State private var filterEnvDecay: Double = 0.1
@State private var filterEnvSustain: Double = 0.7
@State private var filterEnvRelease: Double = 0.2
@State private var filterEnvDepth: Double = 0.0
```

ヘルパー関数 (秒表示など) は既存の ADSR と同じパターンを再利用。

レイアウト変更（既存 `VStack(spacing: 24)` 内の GroupBox 群を以下に置き換え）:

```swift
let columns = [
    GridItem(.flexible(), spacing: 16),
    GridItem(.flexible(), spacing: 16),
]
LazyVGrid(columns: columns, alignment: .leading, spacing: 16) {
    // 左カラム: amp 系
    GroupBox(label: Text("ADSR")) { /* 既存内容そのまま */ }
    GroupBox(label: Text("Unison")) { /* 既存内容そのまま */ }
    // 右カラム: filter 系
    GroupBox(label: Text("Filter")) { /* 既存内容そのまま */ }
    GroupBox(label: Text("Filter Env")) {
        VStack(alignment: .leading, spacing: 4) {
            // Attack
            HStack {
                Text("Attack")
                Slider(value: $filterEnvAttack, in: 0.001...2.0)
                Text(String(format: "%.3f s", filterEnvAttack))
            }
            .onChange(of: filterEnvAttack) { _, v in engine.setFilterEnvAttack(v) }
            // Decay
            HStack {
                Text("Decay")
                Slider(value: $filterEnvDecay, in: 0.001...2.0)
                Text(String(format: "%.3f s", filterEnvDecay))
            }
            .onChange(of: filterEnvDecay) { _, v in engine.setFilterEnvDecay(v) }
            // Sustain
            HStack {
                Text("Sustain")
                Slider(value: $filterEnvSustain, in: 0.0...1.0)
                Text(String(format: "%.2f", filterEnvSustain))
            }
            .onChange(of: filterEnvSustain) { _, v in engine.setFilterEnvSustain(v) }
            // Release
            HStack {
                Text("Release")
                Slider(value: $filterEnvRelease, in: 0.001...3.0)
                Text(String(format: "%.3f s", filterEnvRelease))
            }
            .onChange(of: filterEnvRelease) { _, v in engine.setFilterEnvRelease(v) }
            // Depth
            HStack {
                Text("Depth")
                Slider(value: $filterEnvDepth, in: -1.0...1.0)
                Text(String(format: "%+.2f", filterEnvDepth))
            }
            .onChange(of: filterEnvDepth) { _, v in engine.setFilterEnvDepth(v) }
        }
    }
}
```

レイアウト調整時の注意:
- 既存 ADSR / Unison / Filter GroupBox の内部スタイル（font / frame width / padding）はそのまま流用
- ScrollView でラップする必要があるかどうかは実機で確認。iPad 11inch 縦持ちで 4 GroupBox が収まらない場合は外側を `ScrollView` で囲う

- [ ] **Step 7: iOS ビルド確認**

Run: `mise run ios-build`
Expected: ビルド成功、warning なし。

- [ ] **Step 8: 実機 / シミュレータでレイアウト確認**

iPad simulator で起動し、2 列レイアウトが想定どおりに見えること、各スライダーが動作することを確認。

- [ ] **Step 9: UI commit**

```bash
git add ios/Moire/ContentView.swift
git ai-commit
```

Commit message hint: behavioral — add Filter Env GroupBox and switch ContentView control sections to a two-column grid.

---

## Task 4: 実機検証 + docs

**Files:**
- Modify: `README.md`
- Modify: `CHANGE.md`

- [ ] **Step 1: 実機検証**

確認項目:
- Depth = 0 で M5e と同じ挙動 (filter env は鳴っているが cutoff に影響しない)
- Filter Cutoff 200Hz / Depth +1 / Attack 0.005s / Decay 0.5s で、押した瞬間に音が開いて落ち着く「シンセらしい」音になる
- Depth = -1 で逆方向 (押すと閉じる)
- 連打でプチプチが出ないこと
- 2 列レイアウトが iPad 縦/横で見やすいこと

- [ ] **Step 2: README.md Status に M5f を追記**

```diff
- [x] M5e: per-voice Filter (TPT SVF、LPF / HPF / BPF) (`docs/superpowers/plans/2026-05-18-moire-m5e-filter.md`)
+ [x] M5e: per-voice Filter (TPT SVF、LPF / HPF / BPF) (`docs/superpowers/plans/2026-05-18-moire-m5e-filter.md`)
+ [x] M5f: Filter envelope (±4 octave cutoff モジュレーション + 2 列 UI レイアウト) (`docs/superpowers/plans/2026-05-18-moire-m5f-filter-envelope.md`)
```

- [ ] **Step 3: CHANGE.md にエントリを追加**

ファイル先頭に M5e の上に挿入する:

```markdown
## M5f: Filter envelope (±4 octave cutoff モジュレーション + 2 列 UI レイアウト)

- 2026-05-18 merged from `feature/m5f-filter-envelope`
- 計画: [docs/superpowers/plans/2026-05-18-moire-m5f-filter-envelope.md](docs/superpowers/plans/2026-05-18-moire-m5f-filter-envelope.md)

変更点:

- `moire::Filter` に `process(input, cutoff_hz)` overload を追加 (Q と Type は内部 atomic を引き続き使うが、cutoff のみ呼び出し側から渡せる)
- `VoiceSlot` に `Envelope filter_env` を追加し、`noteOn` / `noteOff` で amp envelope と同時にトリガ
- `Synth` に `base_filter_cutoff_hz_` / `filter_env_depth_` の atomic を追加。`setFilterEnvAttack/Decay/Sustain/Release/Depth` setter を公開
- `renderFrames` で毎サンプル `modulated_cutoff = base * 2^(depth * filter_env_level * 4)` を計算し、`filter.process(raw, modulated_cutoff)` の overload に渡す
- iOS: `MoireDSPKernel` / AudioEngine に対応する setter を追加、ContentView に Filter Env GroupBox (A/D/S/R + Depth スライダー) を追加
- ContentView の制御 GroupBox 群 (ADSR / Unison / Filter / Filter Env) を `LazyVGrid` の 2 列レイアウトに refactor。iPad の横幅を活用する
- DSP テスト 70 → 73 件 (+3: filter overload 整合、cutoff override clamp、filter env modulation)
- iOS ビルド成功、warning なし
- LFO や複数オシレーター、ステレオ化、AUv3 化は引き続き次マイルストーン以降
```

- [ ] **Step 4: docs commit**

```bash
git add README.md CHANGE.md
git ai-commit
```

Commit message hint: docs — record M5f filter envelope milestone in README and CHANGE.

---

## Self-Review

**1. Spec coverage:**
- Filter env class reuse → Task 2a (Envelope filter_env in VoiceSlot)
- ±4 octave depth → Task 2b (`std::pow(2.0, depth * env * 4.0)`)
- 独立 GroupBox + 2 列レイアウト → Task 3b (LazyVGrid + 4 GroupBox 配置)
- Per-sample modulation → Task 2b (renderFrames 内で計算)
- Depth = 0 で M5e と同じ挙動 → `pow(2, 0) = 1` で base_cutoff そのまま

**2. Type consistency:**
- `base_filter_cutoff_hz_` / `filter_env_depth_` は std::atomic<double>、relaxed
- `Filter::process(input, cutoff_hz)` の cutoff_hz は double
- 出力スケーリング: depth * env * 4 — depth が [-1,+1]、env が [0,1] なので [-4, +4] octave

**3. Order of Tidy First:**
- Task 1a: structural (overload 追加で振る舞いは変わらず)
- Task 2a: structural (フィールドと setter 追加だけ、renderFrames は触らない)
- Task 2b: behavioral (renderFrames で env mod 適用)
- Task 3a / 3b / 4: behavioral / UI / docs

**4. Known risks:**
- `std::pow` を毎サンプル × 24 voice 呼ぶコスト。Apple Silicon でも 24 × 48000 = 1.15M pow/sec。実機で確認し、CPU 過負荷ならルックアップテーブルや `std::exp2` に置き換える
- `setFilterCutoff` は今後 `base_filter_cutoff_hz_` も更新するため、既存の動作 (per-voice filter の cutoff も同期で更新) を維持しつつ整合させる必要がある。実装で両方更新する形にしてある
- `LazyVGrid` の columns 数を 2 でハードコードしているが、iPhone ターゲットでは 1 列にすべき。M5f では iPad のみ対象なので 2 で固定する
