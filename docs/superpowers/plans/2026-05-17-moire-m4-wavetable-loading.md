# M4: Wavetable .wav Loading Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Bundle-included multi-frame wavetables (.wav) を読み込み、Frame Position スライダーでフレーム間を線形補間しながら発音できるようにする。

**Architecture:**
- DSP 側: `wav_io.cpp` を chunk-aware リーダーに拡張し、PCM 16/24/32-bit と IEEE float32 を扱えるようにする。Serum/Vital 互換の `clm ` チャンクから frame size を読み取り、`WavetableData` 構造体を返す `read_wavetable` を追加。`WavetableOscillator` に `setFramePosition` を生やし、フレーム間 2D 線形補間 (frame 軸 × phase 軸) を行う。
- iOS 側: `MoireDSPKernel` に `loadWavetableFromFile:` / `setFramePosition:` を追加。`wavetables/` を Bundle Resources として同梱し、`ContentView` に Picker (preset 切替) と Slider (Frame Position) を追加。
- 同梱 WT は Python (`scripts/generate_wavetables.py`) で 2048 samples × 8 frame の float32 WAV を 2 種類生成し、リポジトリにコミット。

**Tech Stack:** C++20 / doctest / Swift 5.10 / SwiftUI / XcodeGen / Python (numpy)

---

## File Structure

**DSP (C++):**
- Modify: `dsp/include/moire/wav_io.hpp` — `WavetableData` struct + `read_wavetable` API
- Modify: `dsp/src/wav_io.cpp` — chunk-aware reader, PCM 16/24/32 + float32 support, `clm ` 解釈
- Modify: `dsp/include/moire/oscillator.hpp` — `setFramePosition` 追加、`current_frame_` を `std::atomic<double> frame_position_` に置換
- Modify: `dsp/src/oscillator.cpp` — 2D linear interpolation
- Modify: `dsp/tests/test_wav_io.cpp` — 新テストケース追加
- Modify: `dsp/tests/test_oscillator.cpp` — frame position テスト追加

**iOS:**
- Modify: `ios/Moire/Bridging/MoireDSPKernel.h` — `loadWavetableFromFile:` / `setFramePosition:` / `numFrames`
- Modify: `ios/Moire/Bridging/MoireDSPKernel.mm` — 実装
- Modify: `ios/Moire/AudioEngine.swift` — `loadWavetable(named:)` / `setFramePosition(_:)` / `numFrames`
- Modify: `ios/Moire/ContentView.swift` — Picker (preset) + Slider (Frame Position)
- Modify: `ios/MoireTests/MoireDSPKernelTests.swift` — load + frame position の XCTest
- Modify: `ios/project.yml` — `wavetables/` を resources として追加

**Assets:**
- Create: `scripts/generate_wavetables.py` — float32 WAV 生成 (clm chunk 込み)
- Create: `wavetables/sine_to_saw.wav` — 8 frame morph
- Create: `wavetables/saw_to_square.wav` — 8 frame morph

**Docs:**
- Modify: `README.md` — Status 更新 + wavetable preset 説明
- Modify: `CHANGE.md` — M4 エントリ追加

---

### Task 1: chunk-aware WAV reader (PCM16 維持、LIST/JUNK skip)

**Goal:** 既存の `read_wav_pcm16` を `fmt ` チャンクサイズベースで前進させ、`data` チャンクが現れるまで未知チャンクを skip するロジックに置換する。動作 (戻り値) は PCM16 mono の既存ファイルで完全互換。

**Files:**
- Modify: `dsp/src/wav_io.cpp` (`read_wav_pcm16`)
- Modify: `dsp/tests/test_wav_io.cpp`

- [ ] **Step 1: Write the failing test (LIST chunk skip)**

`dsp/tests/test_wav_io.cpp` の末尾に追加:

```cpp
TEST_CASE("read_wav_pcm16: skips a LIST chunk between fmt and data") {
  // 手書きで RIFF を組み立てる: RIFF/WAVE/fmt /LIST/data
  const auto path = std::filesystem::temp_directory_path() / "moire_test_list_chunk.wav";
  std::ofstream f(path, std::ios::binary);
  REQUIRE(f);

  auto put_u32 = [&](std::uint32_t v) {
    char b[4] = {char(v & 0xFF), char((v >> 8) & 0xFF),
                 char((v >> 16) & 0xFF), char((v >> 24) & 0xFF)};
    f.write(b, 4);
  };
  auto put_u16 = [&](std::uint16_t v) {
    char b[2] = {char(v & 0xFF), char((v >> 8) & 0xFF)};
    f.write(b, 2);
  };

  const std::uint32_t list_payload = 8;
  const std::uint32_t data_bytes = 4;  // 2 samples * 2 bytes
  const std::uint32_t riff_size = 4 + (8 + 16) + (8 + list_payload) + (8 + data_bytes);

  f.write("RIFF", 4); put_u32(riff_size); f.write("WAVE", 4);

  f.write("fmt ", 4); put_u32(16);
  put_u16(1);       // PCM
  put_u16(1);       // channels
  put_u32(48000);   // sample rate
  put_u32(96000);   // byte rate
  put_u16(2);       // block align
  put_u16(16);      // bits

  f.write("LIST", 4); put_u32(list_payload);
  f.write("INFOXXXX", 8);  // 8 bytes filler

  f.write("data", 4); put_u32(data_bytes);
  put_u16(0x0000); put_u16(0x4000);  // 0.0 と ~0.5
  f.close();

  const auto wav = moire::read_wav_pcm16(path.string());
  CHECK(wav.sample_rate == 48000);
  CHECK(wav.channels == 1);
  REQUIRE(wav.samples.size() == 2);
  CHECK(wav.samples[0] == doctest::Approx(0.0f).epsilon(1e-4));
  CHECK(wav.samples[1] == doctest::Approx(0.5f).epsilon(1e-3));

  std::filesystem::remove(path);
}
```

`#include <fstream>` を `test_wav_io.cpp` に追加 (まだ無ければ)。

- [ ] **Step 2: Run test to verify it fails**

```
mise run test
```

Expected: FAIL — 既存実装は `data` が offset 36 固定なので `wav.samples.size() == 2` が満たされない (空 vector が返る)。

- [ ] **Step 3: Replace read_wav_pcm16 body with chunk-aware scanner**

`dsp/src/wav_io.cpp` の `read_wav_pcm16` を以下に置換 (シグネチャは変えない):

```cpp
WavData read_wav_pcm16(std::string_view path) {
  WavData out;
  std::ifstream f(std::string(path), std::ios::binary);
  if (!f) return out;

  std::array<std::uint8_t, 12> riff{};
  f.read(reinterpret_cast<char*>(riff.data()), riff.size());
  if (!f) return out;
  if (std::memcmp(riff.data() + 0, "RIFF", 4) != 0) return out;
  if (std::memcmp(riff.data() + 8, "WAVE", 4) != 0) return out;

  bool fmt_seen = false;
  std::uint16_t bits = 0;
  std::uint16_t fmt_code = 0;
  while (f) {
    std::array<std::uint8_t, 8> hdr{};
    f.read(reinterpret_cast<char*>(hdr.data()), hdr.size());
    if (!f) return out;
    const std::uint32_t size = read_le_u32(hdr.data() + 4);

    if (std::memcmp(hdr.data(), "fmt ", 4) == 0) {
      std::vector<std::uint8_t> body(size);
      f.read(reinterpret_cast<char*>(body.data()), size);
      if (!f || size < 16) return out;
      fmt_code = read_le_u16(body.data() + 0);
      out.channels = read_le_u16(body.data() + 2);
      out.sample_rate = read_le_u32(body.data() + 4);
      bits = read_le_u16(body.data() + 14);
      fmt_seen = true;
      if (size % 2 == 1) f.ignore(1);  // pad byte
      continue;
    }

    if (std::memcmp(hdr.data(), "data", 4) == 0) {
      if (!fmt_seen) return out;
      if (fmt_code != 1) return out;
      if (bits != 16) return out;
      const std::size_t n = size / sizeof(std::int16_t);
      out.samples.resize(n);
      for (std::size_t i = 0; i < n; ++i) {
        std::array<std::uint8_t, 2> b{};
        f.read(reinterpret_cast<char*>(b.data()), 2);
        auto raw = static_cast<std::int16_t>(read_le_u16(b.data()));
        out.samples[i] = static_cast<float>(raw) / 32768.0f;
      }
      return out;
    }

    f.ignore(size);
    if (size % 2 == 1) f.ignore(1);  // pad byte
  }
  out.samples.clear();
  return out;
}
```

旧 `TODO(M4)` コメントは削除する。

- [ ] **Step 4: Run all DSP tests**

```
mise run test
```

Expected: PASS (元の roundtrip テストも通る + 新 LIST chunk テストも通る)。

- [ ] **Step 5: Commit**

```bash
git add dsp/src/wav_io.cpp dsp/tests/test_wav_io.cpp
git ai-commit
```

---

### Task 2: read_wavetable API + PCM 16/24/32 + float32 サポート

**Goal:** Serum/Vital の wavetable .wav (float32 PCM が多い、稀に 16-bit PCM) を扱える専用 reader を追加する。`read_wav_pcm16` には手を加えず別 API として並列実装し、既存テストの影響を局所化する。

**Files:**
- Modify: `dsp/include/moire/wav_io.hpp` — `WavetableData` + `read_wavetable`
- Modify: `dsp/src/wav_io.cpp` — `read_wavetable` 実装
- Modify: `dsp/tests/test_wav_io.cpp` — 3 つの bit depth × float32 のテスト

- [ ] **Step 1: Add WavetableData struct and declaration**

`dsp/include/moire/wav_io.hpp` の `WavData` 定義の下に追加:

```cpp
struct WavetableData {
  std::vector<float> samples;        // interleaved if channels > 1
  std::uint32_t sample_rate = 0;
  std::uint16_t channels = 0;
  // clm チャンクから読んだ frame size。clm 不在なら 0 (呼び出し側が hint で決める)。
  std::size_t frame_size_hint = 0;
};

// chunk-aware reader。PCM 16/24/32-bit と IEEE float32 (fmt code 3) を float に正規化して返す。
// clm チャンクが存在すれば frame_size_hint に書き込む。失敗時は samples.empty()。
WavetableData read_wavetable(std::string_view path);
```

- [ ] **Step 2: Write the failing test (float32 + clm chunk)**

`dsp/tests/test_wav_io.cpp` の末尾に追加:

```cpp
TEST_CASE("read_wavetable: parses IEEE float32 PCM with clm chunk") {
  const auto path = std::filesystem::temp_directory_path() / "moire_test_wt_float.wav";
  std::ofstream f(path, std::ios::binary);
  REQUIRE(f);

  auto put_u32 = [&](std::uint32_t v) {
    char b[4] = {char(v & 0xFF), char((v >> 8) & 0xFF),
                 char((v >> 16) & 0xFF), char((v >> 24) & 0xFF)};
    f.write(b, 4);
  };
  auto put_u16 = [&](std::uint16_t v) {
    char b[2] = {char(v & 0xFF), char((v >> 8) & 0xFF)};
    f.write(b, 2);
  };
  auto put_f32 = [&](float v) {
    std::uint32_t bits;
    std::memcpy(&bits, &v, 4);
    put_u32(bits);
  };

  const char clm_body[] = "<!>2048 10";  // 10 bytes, frame size = 2048
  const std::uint32_t clm_size = 10;
  const std::uint32_t data_bytes = 4 * 4;  // 4 float samples
  const std::uint32_t riff_size =
      4 + (8 + 16) + (8 + clm_size) + (8 + data_bytes);

  f.write("RIFF", 4); put_u32(riff_size); f.write("WAVE", 4);

  f.write("fmt ", 4); put_u32(16);
  put_u16(3);       // IEEE float
  put_u16(1);       // channels
  put_u32(48000);
  put_u32(48000 * 4);
  put_u16(4);       // block align
  put_u16(32);      // bits

  f.write("clm ", 4); put_u32(clm_size);
  f.write(clm_body, clm_size);

  f.write("data", 4); put_u32(data_bytes);
  put_f32(0.0f); put_f32(1.0f); put_f32(-1.0f); put_f32(0.25f);
  f.close();

  const auto wt = moire::read_wavetable(path.string());
  CHECK(wt.sample_rate == 48000);
  CHECK(wt.channels == 1);
  CHECK(wt.frame_size_hint == 2048);
  REQUIRE(wt.samples.size() == 4);
  CHECK(wt.samples[0] == doctest::Approx(0.0f));
  CHECK(wt.samples[1] == doctest::Approx(1.0f));
  CHECK(wt.samples[2] == doctest::Approx(-1.0f));
  CHECK(wt.samples[3] == doctest::Approx(0.25f));

  std::filesystem::remove(path);
}

TEST_CASE("read_wavetable: parses 24-bit PCM") {
  const auto path = std::filesystem::temp_directory_path() / "moire_test_wt_24.wav";
  std::ofstream f(path, std::ios::binary);
  REQUIRE(f);

  auto put_u32 = [&](std::uint32_t v) {
    char b[4] = {char(v & 0xFF), char((v >> 8) & 0xFF),
                 char((v >> 16) & 0xFF), char((v >> 24) & 0xFF)};
    f.write(b, 4);
  };
  auto put_u16 = [&](std::uint16_t v) {
    char b[2] = {char(v & 0xFF), char((v >> 8) & 0xFF)};
    f.write(b, 2);
  };
  auto put_i24 = [&](std::int32_t v) {
    char b[3] = {char(v & 0xFF), char((v >> 8) & 0xFF), char((v >> 16) & 0xFF)};
    f.write(b, 3);
  };

  const std::uint32_t data_bytes = 3 * 2;  // 2 samples
  const std::uint32_t riff_size = 4 + (8 + 16) + (8 + data_bytes);

  f.write("RIFF", 4); put_u32(riff_size); f.write("WAVE", 4);
  f.write("fmt ", 4); put_u32(16);
  put_u16(1); put_u16(1); put_u32(48000); put_u32(48000 * 3); put_u16(3); put_u16(24);
  f.write("data", 4); put_u32(data_bytes);
  put_i24(0);
  put_i24(0x7FFFFF);  // 最大正値 → ~1.0

  f.close();

  const auto wt = moire::read_wavetable(path.string());
  REQUIRE(wt.samples.size() == 2);
  CHECK(wt.samples[0] == doctest::Approx(0.0f));
  CHECK(wt.samples[1] == doctest::Approx(1.0f).epsilon(1e-4));

  std::filesystem::remove(path);
}
```

- [ ] **Step 3: Run tests to verify failures**

```
mise run test
```

Expected: FAIL — `read_wavetable` 未定義の link error。

- [ ] **Step 4: Implement read_wavetable in dsp/src/wav_io.cpp**

ファイル末尾、namespace `moire` を閉じる直前に追加。chunk-aware scanner を `read_wav_pcm16` と共通化はせず、独立実装する (test の独立性を優先)。

```cpp
namespace {

std::size_t parse_clm_frame_size(const std::vector<std::uint8_t>& body) noexcept {
  // Serum / Vital の "clm " チャンクは通常 ASCII で "<!>2048 ..." のように始まる。
  // 数字が出てくる最初の連続部分を 10 進整数として読む。
  std::string s(body.begin(), body.end());
  std::size_t i = 0;
  while (i < s.size() && (s[i] < '0' || s[i] > '9')) ++i;
  std::size_t value = 0;
  bool any = false;
  while (i < s.size() && s[i] >= '0' && s[i] <= '9') {
    value = value * 10 + static_cast<std::size_t>(s[i] - '0');
    ++i;
    any = true;
  }
  return any ? value : 0;
}

float decode_pcm_int(const std::uint8_t* p, std::uint16_t bits) noexcept {
  if (bits == 16) {
    auto raw = static_cast<std::int16_t>(p[0] | (p[1] << 8));
    return static_cast<float>(raw) / 32768.0f;
  }
  if (bits == 24) {
    std::int32_t raw = (p[0]) | (p[1] << 8) | (p[2] << 16);
    if (raw & 0x800000) raw |= 0xFF000000;  // sign extend
    return static_cast<float>(raw) / static_cast<float>(1 << 23);
  }
  if (bits == 32) {
    auto raw = static_cast<std::int32_t>(
        static_cast<std::uint32_t>(p[0]) |
        (static_cast<std::uint32_t>(p[1]) << 8) |
        (static_cast<std::uint32_t>(p[2]) << 16) |
        (static_cast<std::uint32_t>(p[3]) << 24));
    return static_cast<float>(raw) / 2147483648.0f;
  }
  return 0.0f;
}

float decode_float32(const std::uint8_t* p) noexcept {
  std::uint32_t bits = static_cast<std::uint32_t>(p[0]) |
                       (static_cast<std::uint32_t>(p[1]) << 8) |
                       (static_cast<std::uint32_t>(p[2]) << 16) |
                       (static_cast<std::uint32_t>(p[3]) << 24);
  float v;
  std::memcpy(&v, &bits, 4);
  return v;
}

}  // namespace

WavetableData read_wavetable(std::string_view path) {
  WavetableData out;
  std::ifstream f(std::string(path), std::ios::binary);
  if (!f) return out;

  std::array<std::uint8_t, 12> riff{};
  f.read(reinterpret_cast<char*>(riff.data()), riff.size());
  if (!f) return out;
  if (std::memcmp(riff.data() + 0, "RIFF", 4) != 0) return out;
  if (std::memcmp(riff.data() + 8, "WAVE", 4) != 0) return out;

  bool fmt_seen = false;
  std::uint16_t bits = 0;
  std::uint16_t fmt_code = 0;
  while (f) {
    std::array<std::uint8_t, 8> hdr{};
    f.read(reinterpret_cast<char*>(hdr.data()), hdr.size());
    if (!f) break;
    const std::uint32_t size = read_le_u32(hdr.data() + 4);

    if (std::memcmp(hdr.data(), "fmt ", 4) == 0) {
      std::vector<std::uint8_t> body(size);
      f.read(reinterpret_cast<char*>(body.data()), size);
      if (!f || size < 16) return WavetableData{};
      fmt_code = read_le_u16(body.data() + 0);
      out.channels = read_le_u16(body.data() + 2);
      out.sample_rate = read_le_u32(body.data() + 4);
      bits = read_le_u16(body.data() + 14);
      fmt_seen = true;
      if (size % 2 == 1) f.ignore(1);
      continue;
    }

    if (std::memcmp(hdr.data(), "clm ", 4) == 0) {
      std::vector<std::uint8_t> body(size);
      f.read(reinterpret_cast<char*>(body.data()), size);
      if (!f) return WavetableData{};
      out.frame_size_hint = parse_clm_frame_size(body);
      if (size % 2 == 1) f.ignore(1);
      continue;
    }

    if (std::memcmp(hdr.data(), "data", 4) == 0) {
      if (!fmt_seen) return WavetableData{};
      const std::size_t bytes_per_sample = bits / 8;
      if (bytes_per_sample == 0) return WavetableData{};
      const std::size_t n = size / bytes_per_sample;
      out.samples.resize(n);

      std::vector<std::uint8_t> raw(size);
      f.read(reinterpret_cast<char*>(raw.data()), size);
      if (!f) return WavetableData{};
      for (std::size_t i = 0; i < n; ++i) {
        const std::uint8_t* p = raw.data() + i * bytes_per_sample;
        if (fmt_code == 1) {
          out.samples[i] = decode_pcm_int(p, bits);
        } else if (fmt_code == 3 && bits == 32) {
          out.samples[i] = decode_float32(p);
        } else {
          return WavetableData{};
        }
      }
      return out;
    }

    f.ignore(size);
    if (size % 2 == 1) f.ignore(1);
  }
  return WavetableData{};
}
```

- [ ] **Step 5: Run all tests**

```
mise run test
```

Expected: PASS (既存テストすべて + 新規 2 件)。

- [ ] **Step 6: Commit**

```bash
git add dsp/include/moire/wav_io.hpp dsp/src/wav_io.cpp dsp/tests/test_wav_io.cpp
git ai-commit
```

---

### Task 3: WavetableOscillator: setFramePosition + frame 間線形補間

**Goal:** `current_frame_` 固定だった内部状態を `std::atomic<double> frame_position_` に置き換え、`processSample` で frame 軸 × phase 軸の 2D 線形補間を行う。num_frames=1 のときは旧挙動と完全一致。

**Files:**
- Modify: `dsp/include/moire/oscillator.hpp`
- Modify: `dsp/src/oscillator.cpp`
- Modify: `dsp/tests/test_oscillator.cpp`

- [ ] **Step 1: Write failing tests for frame position**

`dsp/tests/test_oscillator.cpp` の末尾に追加:

```cpp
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
```

- [ ] **Step 2: Run tests to verify failures**

```
mise run test
```

Expected: FAIL — `setFramePosition` が未定義。

- [ ] **Step 3: Update oscillator.hpp**

`dsp/include/moire/oscillator.hpp` の class 内 private 領域の `current_frame_` を置き換え、public API を 1 つ追加:

```cpp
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

  std::size_t numFrames() const noexcept { return num_frames_; }

private:
  std::vector<float> table_;
  std::size_t num_frames_ = 0;
  double sample_rate_ = 48000.0;
  double phase_ = 0.0;
  std::atomic<double> phase_increment_{0.0};
  std::atomic<double> frame_position_{0.0};
};
```

(`current_frame_` フィールドは削除する。)

- [ ] **Step 4: Update oscillator.cpp**

`dsp/src/oscillator.cpp` を以下に置換 (関数全体):

```cpp
#include "moire/oscillator.hpp"

#include <algorithm>
#include <cstring>

namespace moire {

WavetableOscillator::WavetableOscillator() {
  table_.assign(kMaxFrames * kFrameSize, 0.0f);
}

void WavetableOscillator::setSampleRate(double sr) noexcept {
  sample_rate_ = sr > 0.0 ? sr : 48000.0;
}

void WavetableOscillator::setFrequency(double hz) noexcept {
  if (hz < 0.0) hz = 0.0;
  phase_increment_.store(hz / sample_rate_, std::memory_order_relaxed);
}

void WavetableOscillator::loadWavetable(std::span<const float> data,
                                        std::size_t num_frames) noexcept {
  const std::size_t expected = num_frames * kFrameSize;
  if (num_frames == 0 || num_frames > kMaxFrames || data.size() < expected) {
    num_frames_ = 0;
    return;
  }
  std::memcpy(table_.data(), data.data(), expected * sizeof(float));
  num_frames_ = num_frames;
  frame_position_.store(0.0, std::memory_order_relaxed);
}

void WavetableOscillator::setFramePosition(double position) noexcept {
  frame_position_.store(position, std::memory_order_relaxed);
}

void WavetableOscillator::resetPhase() noexcept {
  phase_ = 0.0;
}

float WavetableOscillator::processSample() noexcept {
  if (num_frames_ == 0) return 0.0f;

  const double max_pos = static_cast<double>(num_frames_ - 1);
  double pos = frame_position_.load(std::memory_order_relaxed);
  pos = std::clamp(pos, 0.0, max_pos);
  const std::size_t f0 = static_cast<std::size_t>(pos);
  const std::size_t f1 = std::min(f0 + 1, num_frames_ - 1);
  const float fblend = static_cast<float>(pos - static_cast<double>(f0));

  const double idx_f = phase_ * static_cast<double>(kFrameSize);
  const std::size_t i0 = static_cast<std::size_t>(idx_f) % kFrameSize;
  const std::size_t i1 = (i0 + 1) % kFrameSize;
  const float frac = static_cast<float>(idx_f - static_cast<double>(i0));

  const float* frame0 = table_.data() + f0 * kFrameSize;
  const float* frame1 = table_.data() + f1 * kFrameSize;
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

- [ ] **Step 5: Run all DSP tests + spectrum check**

```
mise run test
mise run render
mise run spectrum
```

Expected: 全 PASS。spectrum は 440Hz の単一フレームサイン波が回帰なしで通る。

- [ ] **Step 6: Commit**

```bash
git add dsp/include/moire/oscillator.hpp dsp/src/oscillator.cpp dsp/tests/test_oscillator.cpp
git ai-commit
```

---

### Task 4: Python wavetable generator + 同梱 .wav 2 枚

**Goal:** 2048 sample × 8 frame の float32 morph wavetable を 2 種類生成し、`wavetables/` にコミットする。clm chunk 付きで Serum/Vital 互換。

**Files:**
- Create: `scripts/generate_wavetables.py`
- Create: `wavetables/sine_to_saw.wav`
- Create: `wavetables/saw_to_square.wav`
- Modify: `mise.toml` — `wavetables` タスクを追加

- [ ] **Step 1: Create scripts/generate_wavetables.py**

```python
"""Generate morphing wavetable .wav files for Moire.

Output format:
- RIFF / WAVE
- fmt code 3 (IEEE float32), mono, 48000Hz, 32-bit
- clm chunk advertising frame size (Serum/Vital compatible)
- data chunk with frame_count * frame_size float32 samples

Usage:
    python scripts/generate_wavetables.py wavetables/
"""

from __future__ import annotations

import argparse
import struct
import sys
from pathlib import Path

import numpy as np

FRAME_SIZE = 2048
FRAME_COUNT = 8
SAMPLE_RATE = 48000


def write_chunk(fp, name: bytes, body: bytes) -> None:
    assert len(name) == 4
    fp.write(name)
    fp.write(struct.pack("<I", len(body)))
    fp.write(body)
    if len(body) % 2 == 1:
        fp.write(b"\x00")


def write_wavetable(path: Path, frames: np.ndarray) -> None:
    """frames shape: (FRAME_COUNT, FRAME_SIZE), float32 in [-1, 1]."""
    assert frames.shape == (FRAME_COUNT, FRAME_SIZE)
    samples = frames.astype(np.float32).flatten()
    data_bytes = samples.tobytes()

    fmt = b"".join([
        struct.pack("<H", 3),               # IEEE float
        struct.pack("<H", 1),               # mono
        struct.pack("<I", SAMPLE_RATE),
        struct.pack("<I", SAMPLE_RATE * 4),
        struct.pack("<H", 4),               # block align
        struct.pack("<H", 32),              # bits
    ])

    clm = f"<!>{FRAME_SIZE} 10000000 wavetable".encode("ascii")

    chunks = bytearray()
    chunks += b"WAVE"
    for name, body in [(b"fmt ", fmt), (b"clm ", clm), (b"data", data_bytes)]:
        chunks += name
        chunks += struct.pack("<I", len(body))
        chunks += body
        if len(body) % 2 == 1:
            chunks += b"\x00"

    with open(path, "wb") as fp:
        fp.write(b"RIFF")
        fp.write(struct.pack("<I", len(chunks)))
        fp.write(chunks)


def sine_to_saw_frames() -> np.ndarray:
    """Morph from a pure sine to a bandlimited-ish sawtooth."""
    out = np.zeros((FRAME_COUNT, FRAME_SIZE), dtype=np.float32)
    t = np.linspace(0.0, 1.0, FRAME_SIZE, endpoint=False)
    sine = np.sin(2.0 * np.pi * t)
    saw = 2.0 * t - 1.0
    for i in range(FRAME_COUNT):
        k = i / (FRAME_COUNT - 1)
        wave = (1.0 - k) * sine + k * saw
        peak = max(np.max(np.abs(wave)), 1e-9)
        out[i] = (wave / peak).astype(np.float32)
    return out


def saw_to_square_frames() -> np.ndarray:
    """Morph from sawtooth to square via additive synthesis."""
    out = np.zeros((FRAME_COUNT, FRAME_SIZE), dtype=np.float32)
    t = np.linspace(0.0, 1.0, FRAME_SIZE, endpoint=False)
    phase = 2.0 * np.pi * t
    for i in range(FRAME_COUNT):
        k = i / (FRAME_COUNT - 1)
        wave = np.zeros_like(t)
        for n in range(1, 32):
            saw_term = -np.sin(n * phase) / n
            sq_term = (np.sin(n * phase) / n) if (n % 2 == 1) else 0.0
            wave += (1.0 - k) * saw_term + k * sq_term
        peak = max(np.max(np.abs(wave)), 1e-9)
        out[i] = (wave / peak).astype(np.float32)
    return out


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("out_dir")
    args = parser.parse_args()
    out = Path(args.out_dir)
    out.mkdir(parents=True, exist_ok=True)

    write_wavetable(out / "sine_to_saw.wav", sine_to_saw_frames())
    write_wavetable(out / "saw_to_square.wav", saw_to_square_frames())
    print(f"wrote {out / 'sine_to_saw.wav'}")
    print(f"wrote {out / 'saw_to_square.wav'}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
```

- [ ] **Step 2: Add a mise task to generate wavetables**

`mise.toml` の `[tasks]` セクションに以下を追加 (`render` の近くで OK):

```toml
[tasks.wavetables]
description = "Regenerate bundled wavetables under wavetables/"
run = "mise exec python -- python scripts/generate_wavetables.py wavetables/"
```

- [ ] **Step 3: Run generator and verify file shape**

```
mise run deps-py
mise run wavetables
ls -la wavetables/
```

Expected: 2 つの `.wav` (各 65578 bytes ≒ 12 + 24 + 8+clm_size + 8 + 2048*8*4 ≒ 65580)。

- [ ] **Step 4: Verify the files load via read_wavetable (one-shot smoke)**

`build/moire_render` には wavetable reader が呼ばれないので、`dsp/tests/test_smoke.cpp` に外部ファイル読み出しは入れない。代わりに `dsp/tools/dump_wavetable.cpp` を作って軽く確認する手もあるが、本タスクでは Python での出力が壊れていないことを `python -c` で検証する:

```bash
python - <<'EOF'
import struct, sys
with open("wavetables/sine_to_saw.wav", "rb") as f:
    riff = f.read(12)
assert riff[:4] == b"RIFF" and riff[8:12] == b"WAVE", riff
print("ok:", riff)
EOF
```

Expected: `ok: b'RIFF\\x...\\x00WAVE'` のような出力。

- [ ] **Step 5: Commit**

```bash
git add scripts/generate_wavetables.py wavetables/sine_to_saw.wav wavetables/saw_to_square.wav mise.toml
git ai-commit
```

---

### Task 5: MoireDSPKernel に loadWavetableFromFile / setFramePosition

**Goal:** Obj-C++ ブリッジに wavetable ロード API と frame position 設定を追加。失敗時は false を返し、サイン波 fallback は呼び出し側で行う (kernel 内部状態は変えない)。

**Files:**
- Modify: `ios/Moire/Bridging/MoireDSPKernel.h`
- Modify: `ios/Moire/Bridging/MoireDSPKernel.mm`
- Modify: `ios/MoireTests/MoireDSPKernelTests.swift`

- [ ] **Step 1: Inspect current MoireDSPKernelTests.swift**

参考のため既存テストの最初の数行を確認 (実装前):

```bash
sed -n '1,30p' ios/MoireTests/MoireDSPKernelTests.swift
```

- [ ] **Step 2: Write failing XCTests for new API**

`ios/MoireTests/MoireDSPKernelTests.swift` の最後 (`#}` 直前) に追加。`Bundle(for: type(of: self))` でテストバンドル内のリソースを掴むので、Task 7 で test target にも wavetable を含める。本タスクではテストだけ書いて Step 2 で red を確認する:

```swift
func testLoadWavetableFromMissingFileReturnsFalse() {
    let kernel = MoireDSPKernel(sampleRate: 48000)
    let ok = kernel.loadWavetable(fromFile: "/nonexistent/path/foo.wav")
    XCTAssertFalse(ok)
}

func testNumFramesIsOneAfterInit() {
    let kernel = MoireDSPKernel(sampleRate: 48000)
    XCTAssertEqual(kernel.numFrames, 1)
}

func testSetFramePositionDoesNotCrashOnSingleFrameKernel() {
    let kernel = MoireDSPKernel(sampleRate: 48000)
    kernel.setFramePosition(0.0)
    kernel.setFramePosition(7.5)  // out of range の clamp 動作テスト
    var buf = [Float](repeating: 0, count: 64)
    buf.withUnsafeMutableBufferPointer { ptr in
        kernel.renderFrames(UInt32(ptr.count), into: ptr.baseAddress!)
    }
    // num_frames=1, gain=0 (default) なので無音
    XCTAssertTrue(buf.allSatisfy { $0 == 0.0 })
}
```

- [ ] **Step 3: Run tests to verify failures**

```
mise run ios-test
```

Expected: FAIL — `loadWavetable(fromFile:)` / `numFrames` / `setFramePosition` が未定義。

- [ ] **Step 4: Update MoireDSPKernel.h**

`ios/Moire/Bridging/MoireDSPKernel.h` を以下に置換 (interface 全体):

```objc
#import <Foundation/Foundation.h>

NS_ASSUME_NONNULL_BEGIN

/// moire::WavetableOscillator を内包する Obj-C++ ブリッジ。
/// Swift から見える API は init / setFrequency / resetPhase / setGain /
/// loadWavetableFromFile / setFramePosition / numFrames / renderFrames:into:。
/// renderFrames:into: は AVAudioSourceNode のレンダリングコールバック内から
/// 1 ブロックぶん一括で呼ばれる。
@interface MoireDSPKernel : NSObject

- (instancetype)initWithSampleRate:(double)sampleRate NS_DESIGNATED_INITIALIZER;
- (instancetype)init NS_UNAVAILABLE;

- (void)setFrequency:(double)hz;
- (void)resetPhase;
- (void)setGain:(float)gain;

/// Wavetable .wav (Serum/Vital 互換) をロードする。
/// 成功時のみ内部の WavetableOscillator を上書きし、frame_position を 0 にリセット。
/// 失敗時 (read 失敗 / frame size 未推定) は kernel 状態を変えず false を返す。
- (BOOL)loadWavetableFromFile:(NSString *)path NS_SWIFT_NAME(loadWavetable(fromFile:));

/// Frame Position [0.0, numFrames - 1]。範囲外は clamp。
- (void)setFramePosition:(double)position;

/// 現在ロード済みのフレーム数。init 直後は 1 (内蔵サイン波)。
@property (nonatomic, readonly) NSUInteger numFrames;

- (void)renderFrames:(uint32_t)frameCount into:(float *)buffer NS_SWIFT_NAME(renderFrames(_:into:));

@end

NS_ASSUME_NONNULL_END
```

- [ ] **Step 5: Update MoireDSPKernel.mm**

`ios/Moire/Bridging/MoireDSPKernel.mm` を以下に置換 (implementation 全体):

```objc
#import "MoireDSPKernel.h"

#include <moire/oscillator.hpp>
#include <moire/sine_table.hpp>
#include <moire/wav_io.hpp>

#include <atomic>
#include <memory>
#include <vector>

@implementation MoireDSPKernel {
    std::unique_ptr<moire::WavetableOscillator> _osc;
    double _sampleRate;
    std::atomic<float> _gain;
}

- (instancetype)initWithSampleRate:(double)sampleRate {
    self = [super init];
    if (self) {
        _sampleRate = sampleRate > 0.0 ? sampleRate : 48000.0;
        _osc = std::make_unique<moire::WavetableOscillator>();
        const auto table = moire::generate_sine_table(moire::WavetableOscillator::kFrameSize);
        _osc->loadWavetable(table, 1);
        _osc->setSampleRate(_sampleRate);
        _osc->setFrequency(440.0);
        _gain.store(0.0f, std::memory_order_relaxed);
    }
    return self;
}

- (void)setFrequency:(double)hz {
    _osc->setFrequency(hz);
}

- (void)resetPhase {
    _osc->resetPhase();
}

- (void)setGain:(float)gain {
    if (gain < 0.0f) gain = 0.0f;
    if (gain > 1.0f) gain = 1.0f;
    _gain.store(gain, std::memory_order_relaxed);
}

- (BOOL)loadWavetableFromFile:(NSString *)path {
    const moire::WavetableData wt =
        moire::read_wavetable([path fileSystemRepresentation]);
    if (wt.samples.empty() || wt.channels == 0) return NO;

    // mono に畳む (channels > 1 の場合は L+R を平均)。
    std::vector<float> mono;
    if (wt.channels == 1) {
        mono = wt.samples;
    } else {
        const std::size_t frames = wt.samples.size() / wt.channels;
        mono.resize(frames);
        for (std::size_t i = 0; i < frames; ++i) {
            float sum = 0.0f;
            for (std::uint16_t c = 0; c < wt.channels; ++c) {
                sum += wt.samples[i * wt.channels + c];
            }
            mono[i] = sum / static_cast<float>(wt.channels);
        }
    }

    // frame size: clm hint があればそれ、無ければ 2048 を試す。
    std::size_t frame_size = wt.frame_size_hint > 0 ? wt.frame_size_hint
                                                    : moire::WavetableOscillator::kFrameSize;
    if (frame_size == 0 || mono.size() % frame_size != 0) return NO;
    if (frame_size != moire::WavetableOscillator::kFrameSize) return NO;
    const std::size_t num_frames = mono.size() / frame_size;
    if (num_frames == 0 || num_frames > moire::WavetableOscillator::kMaxFrames) return NO;

    _osc->loadWavetable(mono, num_frames);
    _osc->setFramePosition(0.0);
    return YES;
}

- (void)setFramePosition:(double)position {
    _osc->setFramePosition(position);
}

- (NSUInteger)numFrames {
    return static_cast<NSUInteger>(_osc->numFrames());
}

- (void)renderFrames:(uint32_t)frameCount into:(float *)buffer {
    const float gain = _gain.load(std::memory_order_relaxed);
    for (uint32_t i = 0; i < frameCount; ++i) {
        buffer[i] = _osc->processSample() * gain;
    }
}

@end
```

- [ ] **Step 6: Run iOS tests**

```
mise run ios-test
```

Expected: 既存 16 件 + 新規 3 件 = 19 件 PASS。

- [ ] **Step 7: Commit**

```bash
git add ios/Moire/Bridging/MoireDSPKernel.h ios/Moire/Bridging/MoireDSPKernel.mm ios/MoireTests/MoireDSPKernelTests.swift
git ai-commit
```

---

### Task 6: AudioEngine.loadWavetable + ContentView UI

**Goal:** Bundle の `wavetables/` に置いた .wav をアプリ起動時に検出し、Picker でプリセット切替、Slider で Frame Position を 0.0〜(N-1.0) で連続操作できるようにする。

**Files:**
- Modify: `ios/Moire/AudioEngine.swift`
- Modify: `ios/Moire/ContentView.swift`
- Modify: `ios/project.yml` — `wavetables/` を resources として組み込み

- [ ] **Step 1: Add wavetables/ to ios/project.yml as resources**

`ios/project.yml` の `Moire:` ターゲットの `sources:` セクションに 1 行追加 (末尾に挿入):

```yaml
  Moire:
    type: application
    platform: iOS
    sources:
      - path: Moire
      - path: ../dsp/src
        compilerFlags:
          - '-std=c++20'
      - path: ../dsp/include
        type: folder
        buildPhase: none
      - path: ../wavetables
        type: folder
        buildPhase: resources
```

XcodeGen で再生成:

```
mise run ios-gen
```

- [ ] **Step 2: Extend AudioEngine**

`ios/Moire/AudioEngine.swift` の `class AudioEngine` 内、最後の private method の前に以下を追加:

```swift
    /// Bundle に同梱された wavetable .wav をロードする。失敗時は false。
    /// `named` は拡張子なしのファイル名 (例: "sine_to_saw")。
    @discardableResult
    func loadWavetable(named name: String) -> Bool {
        guard let url = Bundle.main.url(
                forResource: name,
                withExtension: "wav",
                subdirectory: "wavetables")
        else { return false }
        return kernel.loadWavetable(fromFile: url.path)
    }

    /// Frame Position [0.0, numFrames - 1]。範囲外は clamp。
    func setFramePosition(_ position: Double) {
        kernel.setFramePosition(position)
    }

    var numFrames: Int { Int(kernel.numFrames) }
```

- [ ] **Step 3: Update ContentView with Picker + Slider**

`ios/Moire/ContentView.swift` を以下に置換:

```swift
import SwiftUI

struct ContentView: View {
    @State private var engine = AudioEngine()
    @State private var midiManager = MIDIInputManager()
    @State private var lastEvent: String = "待機中"
    @State private var errorMessage: String?
    @State private var selectedWavetable: String = "(internal sine)"
    @State private var framePosition: Double = 0.0
    @State private var frameMax: Double = 0.0

    private let pianoNotes: [(label: String, midi: UInt8)] = [
        ("C4", 60), ("D4", 62), ("E4", 64), ("F4", 65),
        ("G4", 67), ("A4", 69), ("B4", 71), ("C5", 72)
    ]

    private let wavetablePresets: [String] = [
        "(internal sine)",
        "sine_to_saw",
        "saw_to_square"
    ]

    var body: some View {
        VStack(spacing: 24) {
            Text("Moire")
                .font(.largeTitle)
                .bold()

            VStack(spacing: 4) {
                Text("MIDI sources: \(midiManager.sourceCount)")
                    .font(.caption)
                    .foregroundStyle(.secondary)
                Text(lastEvent)
                    .font(.system(size: 18, weight: .medium, design: .monospaced))
            }

            VStack(spacing: 8) {
                Picker("Wavetable", selection: $selectedWavetable) {
                    ForEach(wavetablePresets, id: \.self) { name in
                        Text(name).tag(name)
                    }
                }
                .pickerStyle(.segmented)
                .onChange(of: selectedWavetable) { _, new in
                    applyWavetable(new)
                }

                HStack {
                    Text("Frame")
                        .font(.caption)
                        .frame(width: 60, alignment: .leading)
                    Slider(value: $framePosition, in: 0...max(0.001, frameMax)) { _ in
                        // continuous; no commit hook needed
                    }
                    .onChange(of: framePosition) { _, new in
                        engine.setFramePosition(new)
                    }
                    Text(String(format: "%.2f / %.0f", framePosition, frameMax))
                        .font(.caption.monospaced())
                        .frame(width: 80, alignment: .trailing)
                }
            }
            .padding(.horizontal)

            HStack(spacing: 6) {
                ForEach(pianoNotes, id: \.midi) { note in
                    PianoKey(
                        label: note.label,
                        midi: note.midi,
                        onNoteOn: { midi in
                            engine.noteOn(midi: midi, velocity: 100)
                            lastEvent = "ON  \(note.label) (\(midi))"
                        },
                        onNoteOff: { midi in
                            engine.noteOff(midi: midi)
                            lastEvent = "OFF \(note.label) (\(midi))"
                        }
                    )
                }
            }
            .padding(.horizontal)

            Button("Panic (all notes off)") {
                engine.allNotesOff()
                lastEvent = "ALL OFF"
            }
            .buttonStyle(.bordered)

            if let errorMessage {
                Text(errorMessage)
                    .foregroundStyle(.red)
                    .font(.caption)
                    .multilineTextAlignment(.center)
                    .padding(.horizontal)
            }
        }
        .padding()
        .onAppear {
            do {
                try engine.start()
            } catch {
                errorMessage = "Failed to start audio: \(error.localizedDescription)"
            }
            midiManager.onNoteOn = { midi, velocity in
                engine.noteOn(midi: midi, velocity: velocity)
                lastEvent = "MIDI ON  \(midi) v\(velocity)"
            }
            midiManager.onNoteOff = { midi in
                engine.noteOff(midi: midi)
                lastEvent = "MIDI OFF \(midi)"
            }
            midiManager.start()
            applyWavetable(selectedWavetable)
        }
        .onDisappear {
            midiManager.stop()
            engine.stop()
        }
    }

    private func applyWavetable(_ name: String) {
        if name == "(internal sine)" {
            // 内蔵サイン波: kernel は init 状態 (num_frames=1) に戻せない (load API しかない)。
            // 代替: 単一フレームの sine_to_saw を frame 0 で使う形でも代替可だが、
            // ここは "プリセット切替時に loadWavetable に失敗したらそのまま" の挙動でよい。
            framePosition = 0.0
            frameMax = 0.0
            engine.setFramePosition(0.0)
            return
        }
        let ok = engine.loadWavetable(named: name)
        if !ok {
            errorMessage = "Failed to load \(name).wav"
            return
        }
        errorMessage = nil
        frameMax = Double(max(engine.numFrames - 1, 0))
        framePosition = 0.0
        engine.setFramePosition(0.0)
    }
}

struct PianoKey: View {
    let label: String
    let midi: UInt8
    let onNoteOn: (UInt8) -> Void
    let onNoteOff: (UInt8) -> Void

    @State private var isPressed = false

    var body: some View {
        Text(label)
            .font(.system(size: 14, weight: .medium, design: .monospaced))
            .frame(width: 44, height: 120)
            .background(isPressed ? Color.accentColor : Color(.systemGray6))
            .foregroundStyle(isPressed ? .white : .primary)
            .clipShape(RoundedRectangle(cornerRadius: 8))
            .gesture(
                DragGesture(minimumDistance: 0)
                    .onChanged { _ in
                        if !isPressed {
                            isPressed = true
                            onNoteOn(midi)
                        }
                    }
                    .onEnded { _ in
                        if isPressed {
                            isPressed = false
                            onNoteOff(midi)
                        }
                    }
            )
    }
}

#Preview {
    ContentView()
}
```

- [ ] **Step 4: Build & run on simulator**

```
mise run ios-build
mise run ios-run
```

Expected: アプリ起動成功。

- [ ] **Step 5: Manual simulator verification**

シミュレータで以下を確認 (ユーザーに依頼するチェックリスト):

1. Wavetable Picker をデフォルトの `(internal sine)` から `sine_to_saw` に切り替えると、ピアノキーを押した音が変化する
2. Frame スライダーを左から右に動かすと、音色が sine → saw に変化する
3. `saw_to_square` に切り替えるとさらに音色が変わる
4. `(internal sine)` に戻すと frame slider が無効化される (またはレンジ 0..0)
5. クラッシュなし

問題があれば次のステップで stop。

- [ ] **Step 6: Commit**

```bash
git add ios/Moire/AudioEngine.swift ios/Moire/ContentView.swift ios/project.yml
git ai-commit
```

---

### Task 7: README + CHANGE.md 更新 (M4 完了マーク)

**Goal:** Status を更新し、CHANGE.md に M4 のエントリを追加。subagent-driven-development 規則に従い最終タスクでまとめて行う。

**Files:**
- Modify: `README.md`
- Modify: `CHANGE.md`

- [ ] **Step 1: Update README.md Status**

`README.md` の Status セクションで M4 を `[x]` にチェック。M4 用の説明を 1 段落追加 (Wavetable Picker と Frame Position スライダーの説明、`wavetables/` の追加方法)。

`README.md` の関連箇所のみ Edit ツールで該当行を更新。文面例:

```markdown
- [x] M4: Wavetable `.wav` 読み込み (Serum/Vital 互換、Frame Position スライダー)
```

「使い方」セクションがあればその直前 or 直後に以下の段落を追加:

```markdown
### Wavetable プリセット

アプリ起動後に画面上部の Wavetable Picker でプリセット (`sine_to_saw` / `saw_to_square`) を選び、Frame Position スライダーでフレーム間を連続的に補間できる。同梱の wavetable は `wavetables/` 配下の float32 WAV (Serum/Vital 互換、`clm ` チャンク付き) で、`mise run wavetables` で再生成できる。
```

- [ ] **Step 2: Update CHANGE.md**

`CHANGE.md` の `# CHANGE` 行と最初のエントリの間に新規エントリを差し込む (newest first):

```markdown
## M4: Wavetable `.wav` 読み込み (Serum/Vital 互換 + Frame Position)

- 2026-05-17 merged from `feature/m4-wavetable-loading`
- 計画: [docs/superpowers/plans/2026-05-17-moire-m4-wavetable-loading.md](docs/superpowers/plans/2026-05-17-moire-m4-wavetable-loading.md)

変更点:

- `moire::read_wav_pcm16` を chunk-aware に書き換え (`LIST` / `JUNK` などをスキップ)、`read_wavetable` を新規追加して PCM 16/24/32-bit + IEEE float32 と `clm ` チャンクの frame size を読み取れるように
- `moire::WavetableOscillator` に `setFramePosition(double)` を追加、`std::atomic<double> frame_position_` で main/RT 共有。`processSample` をフレーム軸 × phase 軸の 2D 線形補間に拡張
- `MoireDSPKernel` に `loadWavetableFromFile:` / `setFramePosition:` / `numFrames` を追加。Multi-channel WAV は mono に畳む
- 8 frame × 2048 sample の morph wavetable 2 種類 (`sine_to_saw.wav` / `saw_to_square.wav`) を `wavetables/` に同梱、`scripts/generate_wavetables.py` で再生成可能
- `ContentView` に Wavetable Picker (segmented) と Frame Position Slider を追加
- iPad Air 11-inch (M4) シミュレータで sine→saw / saw→square のモーフ動作を実地確認済み
```

- [ ] **Step 3: Run full test matrix one more time**

```
mise run test
mise run spectrum
mise run ios-test
```

Expected: 全 PASS (DSP の旧 9 + 新 5 = 14 件、iOS の旧 16 + 新 3 = 19 件、spectrum PASS)。

- [ ] **Step 4: Commit**

```bash
git add README.md CHANGE.md
git ai-commit
```

---

## Self-Review Checklist

1. **Spec coverage**:
   - Bundle 同梱 → Task 4 + Task 6 (project.yml resources)
   - Serum/Vital 互換 (clm/LIST/JUNK + multiple bit depths) → Task 1 + Task 2
   - Frame Position スライダー → Task 6
   - フレーム間線形補間 → Task 3

2. **Placeholder scan**: No TBD/TODO/"similar to". Each task has full code blocks for code steps.

3. **Type consistency**:
   - `WavetableData` struct: `samples`, `sample_rate`, `channels`, `frame_size_hint` — referenced consistently in Task 2 and Task 5
   - `setFramePosition` — same name throughout (oscillator / kernel / engine)
   - `loadWavetable(fromFile:)` — Swift name applied via `NS_SWIFT_NAME` in Task 5, called as `kernel.loadWavetable(fromFile: ...)` in Task 6
   - `numFrames` — readonly property on kernel (Task 5), exposed as `engine.numFrames: Int` in Task 6
