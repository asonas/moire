# Moire M0: 純粋C++ DSPコア + CLIテスト Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** iOS非依存の純粋C++ DSPコアを TDD で構築し、CLIから「サイン波を48kHz 16-bit PCM WAVに書き出す」ところまで動かす。FFTでスペクトルを確認して440Hzに単一ピークが出ていることを検証する。

**Architecture:** `dsp/` 配下に CMake で完結する static library `moire_dsp` を作る。`WavetableOscillator` クラスを中核に据え、リアルタイム関数は `noexcept` + アロケ禁止で書く。テストは doctest (single-header, FetchContent経由)。CLIツール `moire_render` がコアを呼び出して WAV を吐く。Pythonスクリプト `analyze_spectrum.py` で生成WAVのFFTを確認する。

**Tech Stack:** C++20 / CMake 3.24+ / Ninja / doctest 2.4.11 / Python 3.12 + NumPy + SciPy / clang (Apple)

**スコープ外 (後続プラン):**
- M1: iOSアプリ骨格 (SwiftUI + AVAudioEngine、自前DSP非経由でサイン波)
- M2: C++コアを iOS から呼ぶ (`AUAudioUnit` サブクラス + Obj-C++ ブリッジ)
- M3: CoreMIDI 入力
- M4: ウェーブテーブル `.wav` 読み込み + フレーム位置可変
- M5: アンチエイリアシング + ポリ + ユニゾン

---

## File Structure

新規作成するファイルとその責務:

| ファイル | 責務 |
|---|---|
| `dsp/CMakeLists.txt` | static lib `moire_dsp` と exe `moire_render` の定義、テストサブディレクトリ追加 |
| `dsp/include/moire/wav_io.hpp` | WAV読み書きの宣言 (16-bit PCM, モノラル/ステレオ) |
| `dsp/src/wav_io.cpp` | WAV読み書きの実装 (RIFF/fmt/data チャンクのみ) |
| `dsp/include/moire/sine_table.hpp` | サイン波テーブル生成ヘルパー (header-only) |
| `dsp/include/moire/oscillator.hpp` | `WavetableOscillator` の宣言 |
| `dsp/src/oscillator.cpp` | `WavetableOscillator` の実装 |
| `dsp/tests/CMakeLists.txt` | doctest を FetchContent で取得、`moire_tests` をビルド |
| `dsp/tests/test_wav_io.cpp` | WAV読み書きラウンドトリップテスト |
| `dsp/tests/test_oscillator.cpp` | オシレーター数値テスト (RMS/ゼロクロス/周波数) |
| `dsp/tools/render_wav.cpp` | CLI: 440Hzサイン波を1秒WAVに書き出す |
| `scripts/analyze_spectrum.py` | 生成WAVのFFTスペクトルを表示・検証 |
| `dsp/.clang-format` | C++フォーマット設定 |
| `.gitignore` | `build/`, mise/cmake 生成物を除外 |

各ファイルは1責務に絞る。`oscillator.{hpp,cpp}` と `wav_io.{hpp,cpp}` を分離するのは、後のマイルストーンで wav_io はそのまま残るが oscillator は (ウェーブテーブル化・アンチエイリアシング・ボイス管理で) 大きく変わる見込みのため。

---

## Tasks

### Task 0: リポジトリ初期スケルトン

**Files:**
- Create: `.gitignore`
- Create: `dsp/.clang-format`

- [ ] **Step 1: `.gitignore` を作成**

```gitignore
# Build artifacts
build/
*.dSYM/

# mise / direnv
.mise.local.toml

# macOS
.DS_Store

# Editor
.vscode/
.idea/

# Python
__pycache__/
*.pyc
.venv/
```

- [ ] **Step 2: `dsp/.clang-format` を作成**

```yaml
---
Language: Cpp
BasedOnStyle: LLVM
IndentWidth: 2
ColumnLimit: 100
PointerAlignment: Left
AlwaysBreakTemplateDeclarations: Yes
AllowShortFunctionsOnASingleLine: Empty
SortIncludes: CaseSensitive
```

- [ ] **Step 3: コミット**

```bash
git add .gitignore dsp/.clang-format
git commit -m "Add gitignore and clang-format config"
```

---

### Task 1: CMake スケルトンと最小ビルド

**Files:**
- Create: `dsp/CMakeLists.txt`
- Create: `dsp/include/moire/version.hpp`

- [ ] **Step 1: `dsp/include/moire/version.hpp` を作成 (空ヘッダで CMake 検証用)**

```cpp
#pragma once

namespace moire {
inline constexpr const char* kVersion = "0.0.1";
}
```

- [ ] **Step 2: `dsp/CMakeLists.txt` を作成**

```cmake
cmake_minimum_required(VERSION 3.24)
project(moire_dsp CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

add_library(moire_dsp STATIC)
target_include_directories(moire_dsp PUBLIC include)
target_compile_options(moire_dsp PRIVATE
  -Wall -Wextra -Wpedantic -Werror
)

# ソースが追加されるまで INTERFACE 扱いを避けるためダミーソースを当てる
target_sources(moire_dsp PRIVATE include/moire/version.hpp)
set_source_files_properties(include/moire/version.hpp PROPERTIES HEADER_FILE_ONLY TRUE)
# 空 lib を作るためのプレースホルダ
file(WRITE ${CMAKE_CURRENT_BINARY_DIR}/dummy.cpp "namespace moire { void _dummy() {} }\n")
target_sources(moire_dsp PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/dummy.cpp)

enable_testing()
```

- [ ] **Step 3: ビルドして空libが通ることを確認**

Run: `mise run build`
Expected: `[N/N] Linking CXX static library libmoire_dsp.a` で成功

- [ ] **Step 4: コミット**

```bash
git add dsp/CMakeLists.txt dsp/include/moire/version.hpp
git commit -m "Bootstrap CMake skeleton for moire_dsp static library"
```

---

### Task 2: doctest 統合とテスト雛形

**Files:**
- Create: `dsp/tests/CMakeLists.txt`
- Create: `dsp/tests/test_smoke.cpp`
- Modify: `dsp/CMakeLists.txt` (末尾に `add_subdirectory(tests)`)

- [ ] **Step 1: `dsp/tests/test_smoke.cpp` を作成 (失敗テストを書く)**

```cpp
#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest/doctest.h>

TEST_CASE("smoke: doctest is wired up") {
  CHECK(2 + 2 == 5);  // intentionally failing
}
```

- [ ] **Step 2: `dsp/tests/CMakeLists.txt` を作成**

```cmake
include(FetchContent)

FetchContent_Declare(
  doctest
  GIT_REPOSITORY https://github.com/doctest/doctest.git
  GIT_TAG        v2.4.11
)
FetchContent_MakeAvailable(doctest)

add_executable(moire_tests
  test_smoke.cpp
)
target_link_libraries(moire_tests PRIVATE moire_dsp doctest::doctest)
target_compile_options(moire_tests PRIVATE -Wall -Wextra -Wpedantic)

add_test(NAME moire_tests COMMAND moire_tests)
```

- [ ] **Step 3: `dsp/CMakeLists.txt` の末尾に `add_subdirectory(tests)` を追記**

```cmake
# (既存内容は維持)
add_subdirectory(tests)
```

- [ ] **Step 4: テストを実行して失敗することを確認**

Run: `mise run clean && mise run test`
Expected: doctest が `CHECK(2 + 2 == 5)` で FAIL を1件報告、ctest が exit 1

- [ ] **Step 5: テストを成功に書き換える**

`dsp/tests/test_smoke.cpp` の `CHECK(2 + 2 == 5)` を `CHECK(2 + 2 == 4)` に変更。

- [ ] **Step 6: テストを実行して成功することを確認**

Run: `mise run test`
Expected: `test cases: 1 | 1 passed`、ctest が PASS

- [ ] **Step 7: コミット**

```bash
git add dsp/tests/ dsp/CMakeLists.txt
git commit -m "Wire up doctest via FetchContent and run a smoke test"
```

---

### Task 3: WAVライターの最小実装 (RED → GREEN)

**Files:**
- Create: `dsp/include/moire/wav_io.hpp`
- Create: `dsp/src/wav_io.cpp`
- Create: `dsp/tests/test_wav_io.cpp`
- Modify: `dsp/CMakeLists.txt` (lib sources に `src/wav_io.cpp` 追加)
- Modify: `dsp/tests/CMakeLists.txt` (`test_wav_io.cpp` を追加)

- [ ] **Step 1: 失敗テストを書く — `dsp/tests/test_wav_io.cpp`**

```cpp
#include <doctest/doctest.h>
#include <moire/wav_io.hpp>

#include <cstdio>
#include <filesystem>
#include <vector>

TEST_CASE("write_wav_pcm16: produces a file with RIFF header") {
  const auto path = std::filesystem::temp_directory_path() / "moire_test_write.wav";
  std::vector<float> samples(48, 0.0f);  // 1ms of silence at 48kHz

  const bool ok = moire::write_wav_pcm16(path.string(), samples, 48000, 1);
  CHECK(ok);
  CHECK(std::filesystem::exists(path));
  CHECK(std::filesystem::file_size(path) == 44 + samples.size() * 2);

  std::filesystem::remove(path);
}
```

- [ ] **Step 2: 関数宣言ヘッダを作成 — `dsp/include/moire/wav_io.hpp`**

```cpp
#pragma once

#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace moire {

// 16-bit PCM WAV ファイルを書き出す。
// samples は [-1.0, 1.0] にクリップ後 int16 にスケールする。
// 戻り値: 書き込み成功で true。
bool write_wav_pcm16(std::string_view path,
                     std::span<const float> samples,
                     std::uint32_t sample_rate,
                     std::uint16_t channels) noexcept;

struct WavData {
  std::vector<float> samples;
  std::uint32_t sample_rate = 0;
  std::uint16_t channels = 0;
};

// 16-bit PCM WAV を読み込む。失敗時は samples.empty() == true。
WavData read_wav_pcm16(std::string_view path);

}  // namespace moire
```

- [ ] **Step 3: 実装を書く — `dsp/src/wav_io.cpp`**

```cpp
#include "moire/wav_io.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>

namespace moire {

namespace {

void write_le_u32(std::array<std::uint8_t, 4>& out, std::uint32_t v) {
  out[0] = static_cast<std::uint8_t>(v & 0xFF);
  out[1] = static_cast<std::uint8_t>((v >> 8) & 0xFF);
  out[2] = static_cast<std::uint8_t>((v >> 16) & 0xFF);
  out[3] = static_cast<std::uint8_t>((v >> 24) & 0xFF);
}

void write_le_u16(std::array<std::uint8_t, 2>& out, std::uint16_t v) {
  out[0] = static_cast<std::uint8_t>(v & 0xFF);
  out[1] = static_cast<std::uint8_t>((v >> 8) & 0xFF);
}

std::uint32_t read_le_u32(const std::uint8_t* p) {
  return static_cast<std::uint32_t>(p[0]) |
         (static_cast<std::uint32_t>(p[1]) << 8) |
         (static_cast<std::uint32_t>(p[2]) << 16) |
         (static_cast<std::uint32_t>(p[3]) << 24);
}

std::uint16_t read_le_u16(const std::uint8_t* p) {
  return static_cast<std::uint16_t>(p[0]) | (static_cast<std::uint16_t>(p[1]) << 8);
}

}  // namespace

bool write_wav_pcm16(std::string_view path,
                     std::span<const float> samples,
                     std::uint32_t sample_rate,
                     std::uint16_t channels) noexcept {
  if (channels == 0 || sample_rate == 0) return false;

  std::ofstream f(std::string(path), std::ios::binary);
  if (!f) return false;

  const std::uint16_t bits_per_sample = 16;
  const std::uint16_t block_align = channels * bits_per_sample / 8;
  const std::uint32_t byte_rate = sample_rate * block_align;
  const std::uint32_t data_bytes =
      static_cast<std::uint32_t>(samples.size()) * sizeof(std::int16_t);
  const std::uint32_t riff_size = 36 + data_bytes;

  std::array<std::uint8_t, 4> buf4{};
  std::array<std::uint8_t, 2> buf2{};

  f.write("RIFF", 4);
  write_le_u32(buf4, riff_size);
  f.write(reinterpret_cast<char*>(buf4.data()), 4);
  f.write("WAVE", 4);

  f.write("fmt ", 4);
  write_le_u32(buf4, 16);
  f.write(reinterpret_cast<char*>(buf4.data()), 4);
  write_le_u16(buf2, 1);  // PCM
  f.write(reinterpret_cast<char*>(buf2.data()), 2);
  write_le_u16(buf2, channels);
  f.write(reinterpret_cast<char*>(buf2.data()), 2);
  write_le_u32(buf4, sample_rate);
  f.write(reinterpret_cast<char*>(buf4.data()), 4);
  write_le_u32(buf4, byte_rate);
  f.write(reinterpret_cast<char*>(buf4.data()), 4);
  write_le_u16(buf2, block_align);
  f.write(reinterpret_cast<char*>(buf2.data()), 2);
  write_le_u16(buf2, bits_per_sample);
  f.write(reinterpret_cast<char*>(buf2.data()), 2);

  f.write("data", 4);
  write_le_u32(buf4, data_bytes);
  f.write(reinterpret_cast<char*>(buf4.data()), 4);

  for (float s : samples) {
    float clipped = std::clamp(s, -1.0f, 1.0f);
    auto i = static_cast<std::int16_t>(std::lround(clipped * 32767.0f));
    write_le_u16(buf2, static_cast<std::uint16_t>(i));
    f.write(reinterpret_cast<char*>(buf2.data()), 2);
  }

  return static_cast<bool>(f);
}

WavData read_wav_pcm16(std::string_view path) {
  WavData out;
  std::ifstream f(std::string(path), std::ios::binary);
  if (!f) return out;

  std::array<std::uint8_t, 44> header{};
  f.read(reinterpret_cast<char*>(header.data()), header.size());
  if (!f) return out;

  if (std::memcmp(header.data() + 0, "RIFF", 4) != 0) return out;
  if (std::memcmp(header.data() + 8, "WAVE", 4) != 0) return out;
  if (std::memcmp(header.data() + 12, "fmt ", 4) != 0) return out;

  const std::uint16_t fmt_code = read_le_u16(header.data() + 20);
  if (fmt_code != 1) return out;  // PCM only

  out.channels = read_le_u16(header.data() + 22);
  out.sample_rate = read_le_u32(header.data() + 24);
  const std::uint16_t bits = read_le_u16(header.data() + 34);
  if (bits != 16) return out;

  if (std::memcmp(header.data() + 36, "data", 4) != 0) return out;
  const std::uint32_t data_bytes = read_le_u32(header.data() + 40);

  const std::size_t n = data_bytes / sizeof(std::int16_t);
  out.samples.resize(n);
  for (std::size_t i = 0; i < n; ++i) {
    std::array<std::uint8_t, 2> b{};
    f.read(reinterpret_cast<char*>(b.data()), 2);
    auto raw = static_cast<std::int16_t>(read_le_u16(b.data()));
    out.samples[i] = static_cast<float>(raw) / 32768.0f;
  }
  return out;
}

}  // namespace moire
```

- [ ] **Step 4: ライブラリと CMake 設定を更新**

`dsp/CMakeLists.txt` の `target_sources(moire_dsp PRIVATE include/moire/version.hpp)` の下に `src/wav_io.cpp` を追加。Task 1 で書いたダミーソース (`dummy.cpp`) は削除する。

```cmake
target_sources(moire_dsp
  PRIVATE
    src/wav_io.cpp
)
target_sources(moire_dsp PRIVATE include/moire/version.hpp include/moire/wav_io.hpp)
set_source_files_properties(
  include/moire/version.hpp
  include/moire/wav_io.hpp
  PROPERTIES HEADER_FILE_ONLY TRUE
)
```

`dummy.cpp` を target_sources から外し、`file(WRITE ...)` の行も削除する。

`dsp/tests/CMakeLists.txt` の `add_executable(moire_tests ...)` に `test_wav_io.cpp` を追加:

```cmake
add_executable(moire_tests
  test_smoke.cpp
  test_wav_io.cpp
)
```

- [ ] **Step 5: テスト実行して PASS を確認**

Run: `mise run test`
Expected: `test cases: 2 | 2 passed`

- [ ] **Step 6: コミット**

```bash
git add dsp/include/moire/wav_io.hpp dsp/src/wav_io.cpp dsp/tests/test_wav_io.cpp dsp/CMakeLists.txt dsp/tests/CMakeLists.txt
git commit -m "Add 16-bit PCM WAV writer with file size assertion"
```

---

### Task 4: WAVラウンドトリップテスト

**Files:**
- Modify: `dsp/tests/test_wav_io.cpp`

- [ ] **Step 1: ラウンドトリップテストを追加 (失敗する状態)**

`dsp/tests/test_wav_io.cpp` に以下のテストを追加:

```cpp
TEST_CASE("wav_io: write then read recovers samples within int16 quantization") {
  const auto path = std::filesystem::temp_directory_path() / "moire_test_roundtrip.wav";
  std::vector<float> in;
  in.reserve(480);
  for (int i = 0; i < 480; ++i) {
    in.push_back(static_cast<float>(i) / 480.0f - 0.5f);  // -0.5 .. ~0.5
  }

  REQUIRE(moire::write_wav_pcm16(path.string(), in, 48000, 1));
  const auto data = moire::read_wav_pcm16(path.string());

  CHECK(data.sample_rate == 48000);
  CHECK(data.channels == 1);
  REQUIRE(data.samples.size() == in.size());

  // int16 量子化誤差: 1/32768 ≈ 3.05e-5。許容幅 1e-4 で十分。
  for (std::size_t i = 0; i < in.size(); ++i) {
    CHECK(data.samples[i] == doctest::Approx(in[i]).epsilon(1e-4));
  }

  std::filesystem::remove(path);
}
```

- [ ] **Step 2: テストを実行して PASS を確認**

Run: `mise run test`
Expected: `test cases: 3 | 3 passed`

(`read_wav_pcm16` は Task 3 で既に実装済みなので追加コードは不要)

- [ ] **Step 3: コミット**

```bash
git add dsp/tests/test_wav_io.cpp
git commit -m "Add WAV write/read round-trip test"
```

---

### Task 5: サインテーブル生成ヘルパー

**Files:**
- Create: `dsp/include/moire/sine_table.hpp`
- Create: `dsp/tests/test_sine_table.cpp`
- Modify: `dsp/tests/CMakeLists.txt`

- [ ] **Step 1: 失敗テストを書く — `dsp/tests/test_sine_table.cpp`**

```cpp
#include <doctest/doctest.h>
#include <moire/sine_table.hpp>

#include <cmath>

TEST_CASE("generate_sine_table: returns N samples of one sine cycle, amplitude 1.0") {
  auto table = moire::generate_sine_table(2048);
  REQUIRE(table.size() == 2048);

  // 先頭は sin(0) = 0
  CHECK(table[0] == doctest::Approx(0.0).epsilon(1e-6));
  // 1/4 地点で sin(pi/2) = 1
  CHECK(table[512] == doctest::Approx(1.0).epsilon(1e-3));
  // 1/2 地点で sin(pi) = 0
  CHECK(table[1024] == doctest::Approx(0.0).epsilon(1e-3));
  // 3/4 地点で sin(3pi/2) = -1
  CHECK(table[1536] == doctest::Approx(-1.0).epsilon(1e-3));
}

TEST_CASE("generate_sine_table: DC-free (mean ~ 0)") {
  auto table = moire::generate_sine_table(2048);
  double sum = 0.0;
  for (float v : table) sum += v;
  const double mean = sum / table.size();
  CHECK(std::abs(mean) < 1e-6);
}
```

- [ ] **Step 2: `dsp/include/moire/sine_table.hpp` を作成 (header-only)**

```cpp
#pragma once

#include <cmath>
#include <cstddef>
#include <numbers>
#include <vector>

namespace moire {

// N サンプルでサイン波1周期を表すテーブルを生成する。
// 戻り値は [-1.0, 1.0] の float、要素 i は sin(2*pi*i/N)。
inline std::vector<float> generate_sine_table(std::size_t n) {
  std::vector<float> out(n);
  const double two_pi = 2.0 * std::numbers::pi;
  for (std::size_t i = 0; i < n; ++i) {
    out[i] = static_cast<float>(std::sin(two_pi * static_cast<double>(i) / static_cast<double>(n)));
  }
  return out;
}

}  // namespace moire
```

- [ ] **Step 3: テストランナーに追加**

`dsp/tests/CMakeLists.txt` の `add_executable(moire_tests ...)` に `test_sine_table.cpp` を追加:

```cmake
add_executable(moire_tests
  test_smoke.cpp
  test_wav_io.cpp
  test_sine_table.cpp
)
```

- [ ] **Step 4: テスト実行して PASS を確認**

Run: `mise run test`
Expected: `test cases: 5 | 5 passed`

- [ ] **Step 5: コミット**

```bash
git add dsp/include/moire/sine_table.hpp dsp/tests/test_sine_table.cpp dsp/tests/CMakeLists.txt
git commit -m "Add header-only sine table generator with DC and shape tests"
```

---

### Task 6: WavetableOscillator — デフォルト構築と無音出力

**Files:**
- Create: `dsp/include/moire/oscillator.hpp`
- Create: `dsp/src/oscillator.cpp`
- Create: `dsp/tests/test_oscillator.cpp`
- Modify: `dsp/CMakeLists.txt`
- Modify: `dsp/tests/CMakeLists.txt`

- [ ] **Step 1: 失敗テストを書く — `dsp/tests/test_oscillator.cpp`**

```cpp
#include <doctest/doctest.h>
#include <moire/oscillator.hpp>

TEST_CASE("WavetableOscillator: default-constructed oscillator outputs zero") {
  moire::WavetableOscillator osc;
  for (int i = 0; i < 100; ++i) {
    CHECK(osc.processSample() == 0.0f);
  }
}
```

- [ ] **Step 2: ヘッダを作成 — `dsp/include/moire/oscillator.hpp`**

```cpp
#pragma once

#include <array>
#include <cstddef>
#include <span>
#include <vector>

namespace moire {

class WavetableOscillator {
public:
  static constexpr std::size_t kFrameSize = 2048;
  static constexpr std::size_t kMaxFrames = 256;

  WavetableOscillator();

  // メインスレッド: アロケOK
  void setSampleRate(double sr) noexcept;
  void setFrequency(double hz) noexcept;
  void loadWavetable(std::span<const float> data, std::size_t num_frames) noexcept;

  // リアルタイムスレッド: アロケ・例外なし
  float processSample() noexcept;
  void resetPhase() noexcept;

  std::size_t numFrames() const noexcept { return num_frames_; }

private:
  std::vector<float> table_;  // size = kMaxFrames * kFrameSize (constructor で確保)
  std::size_t num_frames_ = 0;
  std::size_t current_frame_ = 0;
  double sample_rate_ = 48000.0;
  double phase_ = 0.0;             // [0.0, 1.0)
  double phase_increment_ = 0.0;   // freq / sr
};

}  // namespace moire
```

- [ ] **Step 3: 実装を作成 — `dsp/src/oscillator.cpp`**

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
  // 周波数を変えずにサンプルレートだけ変わったケースに備え、
  // phase_increment_ は setFrequency 呼び出しまで据え置く。
}

void WavetableOscillator::setFrequency(double hz) noexcept {
  if (hz < 0.0) hz = 0.0;
  phase_increment_ = hz / sample_rate_;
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
  current_frame_ = 0;
}

void WavetableOscillator::resetPhase() noexcept {
  phase_ = 0.0;
}

float WavetableOscillator::processSample() noexcept {
  if (num_frames_ == 0) return 0.0f;

  const double idx_f = phase_ * static_cast<double>(kFrameSize);
  const std::size_t i0 = static_cast<std::size_t>(idx_f) % kFrameSize;
  const std::size_t i1 = (i0 + 1) % kFrameSize;
  const float frac = static_cast<float>(idx_f - static_cast<double>(i0));

  const float* frame = table_.data() + current_frame_ * kFrameSize;
  const float out = frame[i0] * (1.0f - frac) + frame[i1] * frac;

  phase_ += phase_increment_;
  while (phase_ >= 1.0) phase_ -= 1.0;
  while (phase_ < 0.0) phase_ += 1.0;
  return out;
}

}  // namespace moire
```

- [ ] **Step 4: ライブラリとテストに追加**

`dsp/CMakeLists.txt` の `target_sources` 群を更新:

```cmake
target_sources(moire_dsp
  PRIVATE
    src/wav_io.cpp
    src/oscillator.cpp
)
target_sources(moire_dsp PRIVATE
  include/moire/version.hpp
  include/moire/wav_io.hpp
  include/moire/sine_table.hpp
  include/moire/oscillator.hpp
)
set_source_files_properties(
  include/moire/version.hpp
  include/moire/wav_io.hpp
  include/moire/sine_table.hpp
  include/moire/oscillator.hpp
  PROPERTIES HEADER_FILE_ONLY TRUE
)
```

`dsp/tests/CMakeLists.txt`:

```cmake
add_executable(moire_tests
  test_smoke.cpp
  test_wav_io.cpp
  test_sine_table.cpp
  test_oscillator.cpp
)
```

- [ ] **Step 5: テスト実行**

Run: `mise run test`
Expected: `test cases: 6 | 6 passed` (5既存 + 1新規)

- [ ] **Step 6: コミット**

```bash
git add dsp/include/moire/oscillator.hpp dsp/src/oscillator.cpp dsp/tests/test_oscillator.cpp dsp/CMakeLists.txt dsp/tests/CMakeLists.txt
git commit -m "Add WavetableOscillator skeleton outputting zero when no table loaded"
```

---

### Task 7: WavetableOscillator — RMSとDCのテスト

**Files:**
- Modify: `dsp/tests/test_oscillator.cpp`

- [ ] **Step 1: 失敗テストを追加**

`dsp/tests/test_oscillator.cpp` に以下を追記:

```cpp
#include <moire/sine_table.hpp>
#include <cmath>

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
```

- [ ] **Step 2: テスト実行**

Run: `mise run test`
Expected: `test cases: 7 | 7 passed` (オシレーター実装は Task 6 で済んでいるため追加実装不要)

- [ ] **Step 3: コミット**

```bash
git add dsp/tests/test_oscillator.cpp
git commit -m "Verify oscillator RMS and DC for 440Hz sine"
```

---

### Task 8: WavetableOscillator — ゼロクロス数で周波数を検証

**Files:**
- Modify: `dsp/tests/test_oscillator.cpp`

- [ ] **Step 1: テスト追加 — ゼロクロスカウンタ**

`dsp/tests/test_oscillator.cpp` のファイル末尾に追加:

```cpp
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
```

- [ ] **Step 2: テスト実行**

Run: `mise run test`
Expected: `test cases: 8 | 8 passed`

- [ ] **Step 3: コミット**

```bash
git add dsp/tests/test_oscillator.cpp
git commit -m "Verify oscillator frequency via zero-crossing count at 440Hz and 880Hz"
```

---

### Task 9: WavetableOscillator — リアルタイム安全性の静的チェック

**Files:**
- Modify: `dsp/tests/test_oscillator.cpp`

- [ ] **Step 1: noexcept とアロケなしを `static_assert` で保証**

`dsp/tests/test_oscillator.cpp` のincludeの直下に追加:

```cpp
// リアルタイム関数は noexcept でなければならない。
static_assert(noexcept(std::declval<moire::WavetableOscillator&>().processSample()),
              "processSample must be noexcept");
static_assert(noexcept(std::declval<moire::WavetableOscillator&>().setFrequency(0.0)),
              "setFrequency must be noexcept (callable from UI without throwing)");
static_assert(noexcept(std::declval<moire::WavetableOscillator&>().resetPhase()),
              "resetPhase must be noexcept");
```

ファイル冒頭の include 群に `#include <utility>` を追加 (`std::declval` 用)。

- [ ] **Step 2: テスト実行 (コンパイル時チェックなので走らせるだけ)**

Run: `mise run test`
Expected: ビルド成功、テスト 8/8 passed (件数は変わらない)

- [ ] **Step 3: コミット**

```bash
git add dsp/tests/test_oscillator.cpp
git commit -m "Static-assert oscillator RT functions are noexcept"
```

---

### Task 10: CLIツール `moire_render`

**Files:**
- Create: `dsp/tools/render_wav.cpp`
- Modify: `dsp/CMakeLists.txt`
- Modify: `mise.toml` (タスク追加)

- [ ] **Step 1: CLI を作成**

`dsp/tools/render_wav.cpp`:

```cpp
#include <moire/oscillator.hpp>
#include <moire/sine_table.hpp>
#include <moire/wav_io.hpp>

#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

namespace {

void print_usage() {
  std::fprintf(stderr,
               "Usage: moire_render <output.wav> [freq_hz=440] [duration_s=1.0]\n");
}

}  // namespace

int main(int argc, char** argv) {
  if (argc < 2) {
    print_usage();
    return 1;
  }
  const std::string out_path = argv[1];
  const double freq = (argc >= 3) ? std::strtod(argv[2], nullptr) : 440.0;
  const double dur = (argc >= 4) ? std::strtod(argv[3], nullptr) : 1.0;
  constexpr std::uint32_t sample_rate = 48000;

  moire::WavetableOscillator osc;
  auto table = moire::generate_sine_table(moire::WavetableOscillator::kFrameSize);
  osc.loadWavetable(table, 1);
  osc.setSampleRate(static_cast<double>(sample_rate));
  osc.setFrequency(freq);

  const std::size_t n = static_cast<std::size_t>(dur * sample_rate);
  std::vector<float> samples(n);
  for (std::size_t i = 0; i < n; ++i) {
    samples[i] = 0.5f * osc.processSample();  // ヘッドルーム -6dB
  }

  if (!moire::write_wav_pcm16(out_path, samples, sample_rate, 1)) {
    std::fprintf(stderr, "failed to write %s\n", out_path.c_str());
    return 2;
  }
  std::printf("wrote %zu samples @ %u Hz (%.3fs, %.1f Hz) -> %s\n",
              n, sample_rate, dur, freq, out_path.c_str());
  return 0;
}
```

- [ ] **Step 2: CMake に exe ターゲットを追加**

`dsp/CMakeLists.txt` の末尾近く、`add_subdirectory(tests)` の**前**に追加:

```cmake
add_executable(moire_render tools/render_wav.cpp)
target_link_libraries(moire_render PRIVATE moire_dsp)
target_compile_options(moire_render PRIVATE -Wall -Wextra -Wpedantic)
```

- [ ] **Step 3: ビルドして実行できることを確認**

Run: `mise run build && $MOIRE_BUILD_DIR/moire_render /tmp/moire_sine440.wav 440 1.0`
Expected: `wrote 48000 samples @ 48000 Hz (1.000s, 440.0 Hz) -> /tmp/moire_sine440.wav`、ファイルが生成される

- [ ] **Step 4: mise タスクに `render` を追加**

`mise.toml` の `[tasks.clean]` の前に追記:

```toml
[tasks.render]
description = "Render a 1s sine WAV via the CLI tool (default 440Hz)"
depends = ["build"]
run = "$MOIRE_BUILD_DIR/moire_render /tmp/moire_sine440.wav 440 1.0"
```

実行確認:

Run: `mise run render`
Expected: 上と同じ出力

- [ ] **Step 5: コミット**

```bash
git add dsp/tools/render_wav.cpp dsp/CMakeLists.txt mise.toml
git commit -m "Add moire_render CLI that produces a sine WAV"
```

---

### Task 11: FFTスペクトル検証スクリプト

**Files:**
- Create: `scripts/analyze_spectrum.py`
- Modify: `mise.toml` (Python依存と`spectrum`タスク)

- [ ] **Step 1: Python依存を `mise.toml` に追加**

`mise.toml` を更新。`[tools]` セクションは既存維持で、ファイル末尾に以下を追記:

```toml
[tasks.deps-py]
description = "Install Python deps for spectrum analysis"
run = "python -m pip install --upgrade --user numpy scipy"

[tasks.spectrum]
description = "Render a 440Hz WAV and verify spectrum peak"
depends = ["render"]
run = "python scripts/analyze_spectrum.py /tmp/moire_sine440.wav --expected-hz 440"
```

- [ ] **Step 2: 依存をインストール**

Run: `mise run deps-py`
Expected: numpy, scipy のインストール成功 (既にあれば "Requirement already satisfied")

- [ ] **Step 3: スクリプトを作成 — `scripts/analyze_spectrum.py`**

```python
"""Verify the spectrum of a generated mono WAV.

Usage:
    python scripts/analyze_spectrum.py path/to/file.wav --expected-hz 440 [--tolerance-hz 2]

Exits 0 if a single dominant peak is within tolerance of the expected
frequency; exits non-zero otherwise.
"""

from __future__ import annotations

import argparse
import sys

import numpy as np
from scipy.io import wavfile


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("path")
    parser.add_argument("--expected-hz", type=float, required=True)
    parser.add_argument("--tolerance-hz", type=float, default=2.0)
    args = parser.parse_args()

    sr, data = wavfile.read(args.path)
    if data.ndim > 1:
        data = data[:, 0]
    samples = data.astype(np.float64) / 32768.0

    # ゼロパディングなしの単純FFT
    spectrum = np.abs(np.fft.rfft(samples))
    freqs = np.fft.rfftfreq(len(samples), d=1.0 / sr)
    peak_idx = int(np.argmax(spectrum))
    peak_hz = freqs[peak_idx]

    diff = abs(peak_hz - args.expected_hz)
    print(f"sample_rate={sr} samples={len(samples)} peak={peak_hz:.2f} Hz")
    print(f"expected={args.expected_hz} Hz, diff={diff:.2f} Hz, tol={args.tolerance_hz} Hz")

    if diff > args.tolerance_hz:
        print("FAIL: peak outside tolerance", file=sys.stderr)
        return 1

    # 2倍高調波が基音より20dB以上小さいことも確認 (補間オシレーターの健全性)
    fundamental_db = 20 * np.log10(spectrum[peak_idx] + 1e-12)
    harmonic_idx = int(round(peak_idx * 2))
    if harmonic_idx < len(spectrum):
        harmonic_db = 20 * np.log10(spectrum[harmonic_idx] + 1e-12)
        thd_margin = fundamental_db - harmonic_db
        print(f"2nd harmonic margin: {thd_margin:.1f} dB")
        if thd_margin < 20.0:
            print("FAIL: 2nd harmonic too loud", file=sys.stderr)
            return 1

    print("PASS")
    return 0


if __name__ == "__main__":
    sys.exit(main())
```

- [ ] **Step 4: 実行して PASS を確認**

Run: `mise run spectrum`
Expected: `peak=440.00 Hz` 前後 + `PASS`

- [ ] **Step 5: コミット**

```bash
git add scripts/analyze_spectrum.py mise.toml
git commit -m "Add spectrum analysis script verifying 440Hz peak"
```

---

### Task 12: ドキュメント更新と最終チェック

**Files:**
- Create: `README.md`
- Modify: `IDEA.md` (相互参照を追加)

- [ ] **Step 1: `README.md` を作成**

```markdown
# moire

iPad向け自作ウェーブテーブルシンセ。背景と設計判断は [IDEA.md](IDEA.md) を、現在進行中の実装計画は [docs/superpowers/plans/](docs/superpowers/plans/) を参照。

## Setup

```bash
mise install      # cmake, ninja, python を導入
mise run doctor   # 必須ツール (Xcode 含む) のバージョン確認
```

## Build & Test (DSP core)

```bash
mise run build    # dsp/ を CMake + Ninja でビルド
mise run test     # doctest 経由でユニットテスト実行
mise run render   # 440Hz サイン波を /tmp/moire_sine440.wav に書き出し
mise run spectrum # 生成WAVのFFTピークを検証
```

## Status

- [x] M0: 純粋C++ DSPコア + CLI (`docs/superpowers/plans/2026-05-16-moire-m0-dsp-core.md`)
- [ ] M1: iOSアプリ骨格 (AVAudioEngineでサイン波)
- [ ] M2: C++コアを iOS から呼ぶ (AUAudioUnit ブリッジ)
- [ ] M3: CoreMIDI 入力
- [ ] M4: ウェーブテーブル `.wav` 読み込み
- [ ] M5: アンチエイリアシング + ポリ + ユニゾン
```

- [ ] **Step 2: M0 完了を確認**

Run: `mise run clean && mise run test && mise run spectrum`
Expected: テスト全件 PASS + spectrum PASS

- [ ] **Step 3: コミット**

```bash
git add README.md
git commit -m "Add README with setup instructions and milestone tracker"
```

---

## Self-Review チェック結果

**1. Spec coverage:**
- IDEA.md §2 (Serum方式WAV): Task 3/4 で 16-bit PCM WAV 読み書きを実装。32-bit float / `clm `チャンクは M4 で対応 (スコープ外と明記済み)。
- IDEA.md §5 (RT安全性): Task 6 でメインスレッド/RTスレッドAPIを分離、Task 9 で `noexcept` を `static_assert` で強制。アロケはコンストラクタの `table_.assign` 1箇所のみ。
- IDEA.md §6 (フレーム間/サンプル間補間): サンプル間補間 (linear) は Task 6 で実装。フレーム間補間 (`current_frame_` 間) は M4 で `num_frames > 1` 対応時に追加 (スコープ外)。
- IDEA.md §7 (CLI でテスト): Task 10/11 で WAV書き出しと FFT 検証を実現。
- IDEA.md §11 (次のステップ): 「サイン波1オシレーター」と「C++ CLI で DSP の感覚を掴む」を Task 10/11 で達成。AVAudioEngine 統合は M1 (後続)。

**2. Placeholder scan:** TODO / TBD / "appropriate error handling" などは含めていない。各ステップに完全なコードを記載。

**3. Type consistency:**
- `WavetableOscillator::processSample()`: Task 6/7/8/9/10 で一貫して `float` 戻り値、引数なし、`noexcept`
- `write_wav_pcm16(path, samples, sample_rate, channels)`: Task 3 で定義した4引数シグネチャを Task 10 で同じ順序で呼んでいる
- `generate_sine_table(n)`: Task 5 で定義した `std::vector<float>` 戻り値、Task 7/10 で同じ呼び出し
- 定数名 `kFrameSize` / `kMaxFrames`: Task 6 で定義し、Task 7/10 で参照 (`moire::WavetableOscillator::kFrameSize`)

---

## Execution Handoff

Plan complete and saved to `docs/superpowers/plans/2026-05-16-moire-m0-dsp-core.md`. Two execution options:

1. **Subagent-Driven (recommended)** — fresh subagent per task, review between tasks, fast iteration
2. **Inline Execution** — execute tasks in this session using executing-plans, batch execution with checkpoints

Which approach?
