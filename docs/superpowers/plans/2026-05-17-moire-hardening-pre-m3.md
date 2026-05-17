# Moire Hardening (Pre-M3) Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** M3 (CoreMIDI 入力) に入る前に、M0〜M2 で積み残した技術的負債を 1 ブランチで一括精算する。具体的には (1) 再生中の周波数変更で発生するデータレースを `std::atomic` で解消、(2) `ios-run` シミュレータ判定の脆さ修正、(3) `mise run ios-build` / `ios-test` の出力を `xcbeautify` で見やすく、(4) `xcode-build-server` で SourceKit-LSP に Xcode ビルドコンテキストを供給。

**Architecture:**
- 中核は `moire::WavetableOscillator` の `phase_increment_` を `std::atomic<double>` に置き換える C++ 修正。M3 のノートオン/オフごとの `setFrequency` 呼び出しでデータレースが起きないようにする。
- mise.toml の `ios-run` を `xcrun simctl list devices booted` ベースに書き直し、同名デバイスが複数あっても booted を優先選択する。
- `xcbeautify` を mise にピンし、`ios-build` / `ios-test` を `2>&1 | xcbeautify` でラップ。
- `xcode-build-server` を brew 経由で導入 (mise registry に無いため)、`mise run ios-bsp-config` でセットアップ、`buildServer.json` をリポジトリルートに置く。

**Tech Stack:** C++20 (`<atomic>`) / Swift / mise / xcbeautify 2.x / xcode-build-server 1.3 / SourceKit-LSP / clangd

**ブランチ名:** `feature/hardening-pre-m3`

**スコープ外:**
- ウェーブテーブル動的差し替え (M4)、ポリ/ユニゾン (M5) のためのフル RT 対応 (今回は `phase_increment_` のみ)
- TSan ビルドモード (将来必要になったら追加)
- xcode-build-server を mise でピン (mise registry 未対応のため brew で固定)

---

## File Structure

| ファイル | 責務 |
|---|---|
| `dsp/include/moire/oscillator.hpp` | **Modify:** `phase_increment_` を `std::atomic<double>` に。`<atomic>` を追加 |
| `dsp/src/oscillator.cpp` | **Modify:** `setFrequency` / `processSample` / `setSampleRate` を atomic 経由に。`<atomic>` 追加 |
| `dsp/tests/test_oscillator.cpp` | **Modify:** lock-free 静的アサート + 並行スモークテスト追加 |
| `mise.toml` | **Modify:** xcbeautify 追加 / ios-build/ios-test/ios-run を改修 / ios-bsp-config 追加 |
| `.clangd` | **Modify:** iOS ファイル用の追加フラグ (best-effort) |
| `README.md` | **Modify:** xcode-build-server セットアップ手順、Hardening が済んだ旨 |
| `CHANGE.md` | **Modify:** 先頭に Hardening エントリ |
| `buildServer.json` | **Create:** xcode-build-server config 出力 (gitignore 検討対象) |
| `.gitignore` | **Modify (場合により):** `buildServer.json` を含めるかどうかは方針次第。チームで共有したい場合はコミット、ローカル設定なら ignore |

`buildServer.json` の扱いは Task 4 で決める (デフォルト: コミットする方向 — Moire は固定スキームしか持たないので共有して問題ない)。

---

## Tasks

### Task 1: WavetableOscillator のデータレース解消

**Files:**
- Modify: `dsp/include/moire/oscillator.hpp`
- Modify: `dsp/src/oscillator.cpp`
- Modify: `dsp/tests/test_oscillator.cpp`

- [ ] **Step 1: ヘッダを修正 — `dsp/include/moire/oscillator.hpp`**

`#include <vector>` の次に `#include <atomic>` を追加。`phase_increment_` の宣言を `std::atomic<double>` に置き換える。完了後のメンバ宣言ブロックは以下:

```cpp
private:
  std::vector<float> table_;  // size = kMaxFrames * kFrameSize (constructor で確保)
  std::size_t num_frames_ = 0;
  std::size_t current_frame_ = 0;
  double sample_rate_ = 48000.0;
  double phase_ = 0.0;                       // [0.0, 1.0)、RT スレッド専有
  std::atomic<double> phase_increment_{0.0}; // freq / sr、main/RT 間共有
```

`#include` セクションは:

```cpp
#include <atomic>
#include <cstddef>
#include <span>
#include <vector>
```

(アルファベット順を維持)

- [ ] **Step 2: 実装を修正 — `dsp/src/oscillator.cpp`**

`<atomic>` の include は不要 (ヘッダから来る)。

`setFrequency` を atomic store に:

```cpp
void WavetableOscillator::setFrequency(double hz) noexcept {
  if (hz < 0.0) hz = 0.0;
  phase_increment_.store(hz / sample_rate_, std::memory_order_relaxed);
}
```

`processSample` 内の `phase_increment_` 読み出しを atomic load に。当該行 (`phase_ += phase_increment_;`) を:

```cpp
phase_ += phase_increment_.load(std::memory_order_relaxed);
```

`setSampleRate` の挙動は仕様上据え置き (`phase_increment_` を再計算しない設計)。コメントは保持。**変更不要**。

- [ ] **Step 3: テストを追加 — `dsp/tests/test_oscillator.cpp`**

ファイル末尾に `#include <atomic>` と `#include <thread>` を冒頭の include セクションに加え (順序維持)、ファイル末尾に以下を追加:

```cpp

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
```

注意: このテストは TSan 無しでは厳密な競合検出はできないが、torn-read で NaN/inf や ±1.0 越えが頻発するならここで拾える。コンパイル時の `static_assert` が真の RT 安全性保証。

- [ ] **Step 4: ビルド + テスト + 既存テストが落ちないことを確認**

```bash
mise run clean && mise run test
```
Expected: doctest 9 ケース (既存 8 + 新規 1)、`** TEST SUCCEEDED **`、`100% tests passed`。

iOS 側もリビルド + テスト:

```bash
mise run ios-build
mise run ios-test
```
Expected: ビルド成功、`MoireDSPKernelTests` 4 件 pass。C++ コア変更が iOS 経由でもそのまま動く。

- [ ] **Step 5: コミット**

```bash
git add dsp/include/moire/oscillator.hpp dsp/src/oscillator.cpp dsp/tests/test_oscillator.cpp
git ai-commit --context "Make WavetableOscillator phase_increment atomic for concurrent setFrequency"
```

---

### Task 2: ios-run のシミュレータ判定を堅牢化

**Files:**
- Modify: `mise.toml`

- [ ] **Step 1: `mise.toml` の `[tasks.ios-run]` を以下に置き換え**

`[tasks.ios-run]` の `run` ブロックを書き換える:

```toml
[tasks.ios-run]
description = "Boot iPad simulator (or reuse a booted one), install Moire, and launch it."
depends = ["ios-build"]
run = """
set -e
DEVICE_NAME="iPad Air 11-inch (M4)"
BUNDLE_ID="com.asonas.moire"

# Booted device があれば優先して使う (名前一致を最初に試し、無ければ booted な iPad を採用)。
DEVICE_ID=$(xcrun simctl list devices booted -j | python3 -c "
import json, sys
data = json.load(sys.stdin)
target_name = '$DEVICE_NAME'
fallback = None
for runtime, devices in data['devices'].items():
    for d in devices:
        if d['state'] != 'Booted':
            continue
        if d['name'] == target_name:
            print(d['udid'])
            sys.exit(0)
        if 'iPad' in d['name'] and fallback is None:
            fallback = d['udid']
if fallback:
    print(fallback)
")

if [ -z "$DEVICE_ID" ]; then
  # 未起動なら DEVICE_NAME の Shutdown インスタンスを起動
  DEVICE_ID=$(xcrun simctl list devices "$DEVICE_NAME" -j | python3 -c "
import json, sys
data = json.load(sys.stdin)
for runtime, devices in data['devices'].items():
    for d in devices:
        if d['name'] == '$DEVICE_NAME' and d['state'] == 'Shutdown':
            print(d['udid'])
            sys.exit(0)
")
  if [ -z "$DEVICE_ID" ]; then
    echo "No simulator named '$DEVICE_NAME' available." >&2
    exit 1
  fi
  xcrun simctl boot "$DEVICE_ID"
fi

open -a Simulator
APP_PATH=$(xcodebuild -project ios/Moire.xcodeproj -scheme Moire -destination "platform=iOS Simulator,id=$DEVICE_ID" -showBuildSettings build 2>/dev/null | awk -F' = ' '/^[[:space:]]*BUILT_PRODUCTS_DIR / {bd=$2} /^[[:space:]]*WRAPPER_NAME / {wn=$2} END {print bd"/"wn}')
xcrun simctl install "$DEVICE_ID" "$APP_PATH"
xcrun simctl launch "$DEVICE_ID" "$BUNDLE_ID"
echo "Launched $BUNDLE_ID on device $DEVICE_ID. Tap the Play button in the Simulator window."
"""
```

ポイント:
- `xcrun simctl list devices booted -j` で JSON 出力 → Python でパース → booted な iPad の UDID を取得。`iPad Air 11-inch (M4)` 名一致が最優先、無ければ任意の booted iPad を fallback。
- UDID で `simctl boot`/`install`/`launch` するので、同名デバイスが複数あっても誤判定しない。
- Python は mise で 3.12 ピン済み。grep/sed/awk 連鎖ではなく構造化パースで安全。

- [ ] **Step 2: 動作確認**

```bash
mise run ios-run
```

(1) 既にシミュレータが起動済みのケース: `Launched com.asonas.moire on device <UDID>...` で完了、エラーなし。
(2) すべて Shutdown のケース: `simctl shutdown all` で全停止 → `mise run ios-run` で booting が走り、起動後にアプリが立ち上がる:

```bash
xcrun simctl shutdown all
mise run ios-run
```

両ケースが通ることを確認。

- [ ] **Step 3: コミット**

```bash
git add mise.toml
git ai-commit --context "Make ios-run prefer a booted iPad simulator and use UDIDs"
```

---

### Task 3: xcbeautify で iOS build/test の出力を見やすく

**Files:**
- Modify: `mise.toml`

- [ ] **Step 1: `mise.toml` の `[tools]` に xcbeautify を追加**

`[tools]` ブロックは以下に拡張:

```toml
[tools]
cmake = "3.30"
ninja = "1.12"
python = "3.12"
xcodegen = "2.42"
xcbeautify = "2.16"
```

- [ ] **Step 2: `mise install` を実行**

```bash
GITHUB_TOKEN="$(gh auth token)" mise install
```
Expected: `xcbeautify@2.16.x` が新規インストール。既存ツールは据え置き。

- [ ] **Step 3: `mise run doctor` でも xcbeautify を見えるようにする**

`[tasks.doctor]` の `run` ブロックの最終行 (`echo "ok"`) の手前に以下を追加:

```bash
xcbeautify --version | xargs echo "xcbeautify:"
```

完了後の `[tasks.doctor]` (の `run`) は以下のような順序:

```bash
cmake --version | head -1
ninja --version | xargs echo "ninja:"
python --version
xcodebuild -version | head -1
swift --version | head -1
xcbeautify --version | xargs echo "xcbeautify:"
echo "ok"
```

- [ ] **Step 4: `[tasks.ios-build]` と `[tasks.ios-test]` を xcbeautify 経由に**

`-quiet` を外し、xcbeautify にパイプ。`set -o pipefail` を付けて xcodebuild の exit code を保持。

```toml
[tasks.ios-build]
description = "Build the Moire iOS app for the iPad Air 11-inch (M4) simulator"
depends = ["ios-gen"]
run = """
set -o pipefail
xcodebuild -project ios/Moire.xcodeproj -scheme Moire -destination 'platform=iOS Simulator,name=iPad Air 11-inch (M4)' build | xcbeautify
"""

[tasks.ios-test]
description = "Run iOS unit tests on the iPad Air 11-inch (M4) simulator"
depends = ["ios-gen"]
run = """
set -o pipefail
xcodebuild test -project ios/Moire.xcodeproj -scheme Moire -destination 'platform=iOS Simulator,name=iPad Air 11-inch (M4)' | xcbeautify
"""
```

- [ ] **Step 5: 動作確認**

```bash
mise run doctor
mise run ios-build
mise run ios-test
```

Expected:
- `doctor`: 最終行 `ok` の手前で `xcbeautify: 2.16.x` が出る
- `ios-build`: xcbeautify の絵文字無し pretty 出力 (`✓ Build Succeeded` の代わりに `Build Succeeded` 等)、CompileC 行が圧縮表示
- `ios-test`: 個別テスト pass/fail が見える形で出る。`** TEST SUCCEEDED **` を含む。`8 tests, 0 failures` 系のサマリが見える

xcbeautify の出力に絵文字が含まれる場合は `--disable-icons` 等で抑制を検討 (ユーザールール「絵文字使用禁止」)。標準では `--renderer terminal` で text only に近い。

- [ ] **Step 6: 絵文字確認**

`xcbeautify --help 2>&1 | grep -i disable` で絵文字制御オプションを確認。xcbeautify 2.x には `--disable-logging` や `--quieter` 等があるが、絵文字制御は `--renderer github-actions` で抑制できる。デフォルトの `--renderer terminal` は色付き + 絵文字を出すことがある。

絵文字が出ると判断したら、上記 `xcodebuild ... | xcbeautify` を `xcodebuild ... | xcbeautify --quieter` に変更し、`mise run ios-build` の出力に絵文字が含まれないことを目視確認 (CLAUDE.md「絵文字使用禁止」遵守のため)。

- [ ] **Step 7: コミット**

```bash
git add mise.toml
git ai-commit --context "Pipe iOS xcodebuild output through xcbeautify and pin via mise"
```

---

### Task 4: xcode-build-server で SourceKit-LSP に Xcode 文脈を渡す

**Files:**
- Modify: `mise.toml`
- Modify: `README.md` (一部、ただし Task 5 で全面更新するのでここではセットアップ手順だけ)
- Create: `buildServer.json` (xcode-build-server config の出力)

- [ ] **Step 1: xcode-build-server を Homebrew で導入**

mise registry には xcode-build-server が無いため、brew で入れる:

```bash
brew install xcode-build-server
xcode-build-server --version
```

Expected: `1.3.0` 前後。

`mise.toml` の `[tools]` セクションのコメントに、xcode-build-server は brew で入れる旨を明記:

```toml
# xcode-build-server は mise registry に無いため、`brew install xcode-build-server` で導入する。
# SourceKit-LSP (Swift LSP) が xcodebuild のビルド設定を参照できるようにし、
# エディタでの Swift 補完・diagnostics 精度を上げるのが目的。
```

この4行コメントを `[tools]` ブロックの直下に追加。

- [ ] **Step 2: `mise run ios-bsp-config` タスクを追加**

`mise.toml` の `[tasks.ios-run]` の前 (`[tasks.ios-test]` の後) に:

```toml
[tasks.ios-bsp-config]
description = "Generate buildServer.json so SourceKit-LSP can read Xcode build settings (requires `brew install xcode-build-server`)"
depends = ["ios-gen"]
run = "xcode-build-server config -project ios/Moire.xcodeproj -scheme Moire"
```

`depends = ["ios-gen"]` で `.xcodeproj` が無いと走らないようにガードする。

- [ ] **Step 3: タスクを実行して `buildServer.json` を生成**

```bash
mise run ios-bsp-config
ls -la buildServer.json
cat buildServer.json
```

Expected: リポジトリルートに `buildServer.json` が作成される。中身は JSON で、`name`, `version`, `bspVersion`, `languages`, `argv` などのフィールドを持つ。`argv` には xcode-build-server のバイナリパスが入る。

- [ ] **Step 4: `buildServer.json` をコミット対象に含めるか判断**

- 含める方針: チーム他メンバーが同じスキームで開発する場合に最初から動く
- 含めない方針: ローカル状態として gitignore

今回は **含める** (Moire は当面シングルプロジェクト、コミットしておけば `git clone` 直後にエディタ補完が動く)。`.gitignore` を変更する必要はない (既に `buildServer.json` は ignore されていない)。

ただし xcode-build-server が `argv` にローカル絶対パス (`/opt/homebrew/bin/xcode-build-server`) を埋め込んだ場合は、人ごとに異なる。`cat buildServer.json` を確認し、絶対パスが含まれていれば編集して相対パス or shell から解決される `xcode-build-server` だけにする:

```json
{
  "name": "xcode build server",
  "argv": ["xcode-build-server"],
  ...
}
```

具体的には `"argv": ["/opt/homebrew/bin/xcode-build-server"]` を `"argv": ["xcode-build-server"]` に書き換える。

- [ ] **Step 5: `.clangd` を更新して iOS Obj-C++ ファイルへの best-effort 改善を入れる**

リポジトリルートの `.clangd` を以下に書き換え (既存の `CompilationDatabase: build` は C++ DSP コア用なので維持しつつ、iOS ファイル用のセクションを追加):

```yaml
---
CompileFlags:
  CompilationDatabase: build
  Add: [-std=c++20]

---
If:
  PathMatch: ios/Moire/Bridging/.*\.(mm|h)$
CompileFlags:
  Add:
    - -xobjective-c++
    - -std=c++20
    - -stdlib=libc++
    - -ISIOS_HEADER_PATH
    - -I${workspaceFolder}/dsp/include
  CompilationDatabase: ""
```

注意: clangd は iOS SDK 自体のパスを知らないため、`UIKit/UIKit.h` などのフレームワークインポートは引き続き解決できないことがある。`MoireDSPKernel.{h,mm}` のように Foundation + プロジェクトヘッダだけのファイルでは改善が見込める。完全な解決は SourceKit-LSP に任せる方針。

`-ISIOS_HEADER_PATH` のような明示的な iOS SDK パス指定は環境依存になるため、追記しない。

- [ ] **Step 6: 動作確認 (エディタ再起動が必要)**

エディタ側で SourceKit-LSP を再起動 (VSCode なら "Restart Server" コマンド)。`ios/Moire/AudioEngine.swift` を開き、`MoireDSPKernel` のシンボル補完が効くこと、`@MainActor` 周りの diagnostic が落ち着くことを確認。

clangd 側は `ios/Moire/Bridging/MoireDSPKernel.h` を開いて `Foundation` のインポートが解決できれば成功。解決できない場合は M5 などで `xcode-build-server` の最新版 (clangd 対応) を再評価する。

(このステップはユーザーが手動で確認する。コミット不要。)

- [ ] **Step 7: コミット**

```bash
git add mise.toml buildServer.json .clangd
git ai-commit --context "Wire up xcode-build-server and tighten clangd config for iOS bridging files"
```

---

### Task 5: README + CHANGE.md 更新

**Files:**
- Modify: `README.md`
- Modify: `CHANGE.md`

- [ ] **Step 1: `README.md` の Setup セクションに xcode-build-server を追記**

`## Setup` の `mise install` の後に以下を追加:

```bash
brew install xcode-build-server  # SourceKit-LSP が Xcode のビルド設定を読めるようにする
mise run ios-bsp-config          # buildServer.json を生成 (Moire.xcodeproj が要る)
```

順序的には:

```markdown
## Setup

```bash
mise install                       # cmake, ninja, python, xcodegen, xcbeautify を導入
brew install xcode-build-server    # iOS エディタ補完を有効化 (任意)
mise run doctor                    # 必須ツール (Xcode 含む) のバージョン確認
```

GitHub API のレート制限に当たった場合は `GITHUB_TOKEN="$(gh auth token)" mise install` で `gh` のトークンを流用できます。

iOS の編集を始めるときは、`mise run ios-gen && mise run ios-bsp-config` で `Moire.xcodeproj` と `buildServer.json` を生成しておくと、エディタの SourceKit-LSP が Xcode ビルド設定を参照できるようになります。
```

- [ ] **Step 2: `README.md` の Status セクションに Hardening 行を追加**

`## Status` の `[x] M2:` の **下** に以下を 1 行挿入:

```markdown
- [x] Hardening: データレース解消 / mise タスク堅牢化 / xcbeautify / xcode-build-server (`docs/superpowers/plans/2026-05-17-moire-hardening-pre-m3.md`)
```

M3 以降の行はそのまま据え置き。Hardening はマイルストーン番号を持たない補助項目として M2 と M3 の間に挟む扱い。

- [ ] **Step 3: `CHANGE.md` の先頭に Hardening エントリを追加**

イントロパラグラフの直後、既存の `## M2: ...` の上に以下を挿入:

````markdown
## Hardening (Pre-M3)

- 2026-05-17 merged from `feature/hardening-pre-m3`
- 計画: [docs/superpowers/plans/2026-05-17-moire-hardening-pre-m3.md](docs/superpowers/plans/2026-05-17-moire-hardening-pre-m3.md)

変更点:

- `moire::WavetableOscillator::phase_increment_` を `std::atomic<double>` に置き換え、`setFrequency` / `processSample` を atomic-aware に。`std::atomic<double>::is_always_lock_free` を `static_assert`。M3 のノートオン/オフごとの周波数変更でデータレースが起きない状態を確保
- `mise run ios-run` を `xcrun simctl list devices booted` ベースに書き直し、同名シミュレータが Shutdown + Booted で複数存在しても booted を優先選択する
- `xcbeautify 2.16` を mise にピンし、`mise run ios-build` / `ios-test` を pretty 出力に。`set -o pipefail` で xcodebuild の exit code を保持
- `xcode-build-server 1.3` (Homebrew) を導入し、`mise run ios-bsp-config` で `buildServer.json` を生成。SourceKit-LSP が Xcode の build settings を参照可能になり、`AudioEngine.swift` 等での Swift 補完精度が向上
- `.clangd` に iOS Bridging ファイル用の best-effort ルールを追加

````

- [ ] **Step 4: 最終検証**

```bash
mise run clean
mise run test         # DSP 9 ケース (Task 1 で +1)
mise run spectrum     # FFT PASS
mise run ios-build    # xcbeautify 経由
mise run ios-test     # MoireDSPKernel 4 ケース
```
すべて成功すること。

- [ ] **Step 5: コミット**

```bash
git add README.md CHANGE.md
git ai-commit --context "Mark Hardening complete in README and CHANGE.md"
```

- [ ] **Step 6: 最終コミット履歴の確認**

```bash
git --no-pager log --oneline main..HEAD
```

5 コミットが並ぶことを確認 (Task 1〜5)。

---

## Self-Review チェック結果

**1. Spec coverage:**
- 4 つの引き継ぎメモすべてカバー: データレース (Task 1)、ios-run (Task 2)、xcbeautify (Task 3)、xcode-build-server + clangd (Task 4)。
- CHANGE.md 追記ルール (changelog-on-merge): Task 5 でカバー。
- IDEA.md §5 (RT 安全性): Task 1 で `std::atomic` パターンを採用、IDEA.md §5 の cutoff 例と同じ memory_order_relaxed。
- M3 への影響: Task 1 完了後、M3 でノートオン/オフが setFrequency を再生中に呼び出しても安全。

**2. Placeholder scan:** TODO / TBD / "適切なエラー処理" / "Task N と同様" を含まない。Task 4 Step 6 はユーザー手動確認なので "コミット不要" と明記、placeholder ではない。

**3. Type consistency:**
- `phase_increment_` は `std::atomic<double>`: Task 1 Step 1 で宣言、Step 2 で `.store(memory_order_relaxed)` / `.load(memory_order_relaxed)` の対称な使い方を一貫させる
- `setFrequency` のシグネチャ (`void setFrequency(double hz) noexcept`): 変更なし、`noexcept` も維持
- mise タスク名 `ios-bsp-config`: Task 4 で定義、README/CHANGE.md で同じ表記
- `buildServer.json`: Task 4 Step 3 で生成、Step 7 でコミット対象、README で参照

---

## Execution Handoff

Plan complete and saved to `docs/superpowers/plans/2026-05-17-moire-hardening-pre-m3.md`. Two execution options:

1. **Subagent-Driven (recommended)** — fresh subagent per task, review between tasks
2. **Inline Execution** — executing-plans, checkpoints

Which approach?
