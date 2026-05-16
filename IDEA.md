# iPad向け自作ウェーブテーブルシンセ 設計メモ

Serum 2をiPadで動かしたい → 動かないので自作する、という流れでまとめた設計ノート。

---

## 1. 前提: Serum 2はiPadで動かない

- Serum 2はmacOS/Windows向けのVST3/AU/AAXプラグイン
- iPadOS版は存在しない(2026年5月時点、Xferフォーラムでも要望段階)
- App Storeにある「SERUM」は別物(ソフトスキル教育アプリ)

iPadで似たことをやりたい場合の選択肢:

- Mac/PCをホストにしてリモート操作(Astropad、Duet、Splashtop)
- 代替シンセ(BLEASS Megalit、Terra Pro + Module Waves、Butter Synth)
- **自作する** ← 今回の方針

---

## 2. Wavetableの形式

業界統一規格はないが、事実上のデファクトがある。

### Serum方式(最も普及)

- 単一WAVファイルにフレームを連結
- フレームサイズ: **2048サンプル固定**が一般的
- ビット深度: 16-bit or 32-bit float
- サンプルレート: 44.1kHz
- 最大256フレーム
- WAVメタデータの `clm ` チャンクにフレームサイズを記録する慣習
- 書かなくても2048サンプル単位で自動分割される

### 他フォーマット

- **Vital**: Serumの`.wav`をそのまま読める。独自の`.vitaltable`(JSONベース)も持つ
- **Bitwig / Ableton**: 2048フレーム前提のWAV

### 結論

**「2048サンプル × Nフレームの単一WAVファイル」** を作っておけば一番つぶしが効く。

---

## 3. アーキテクチャの選択

### 検討した3つの選択肢

| アプローチ | 特徴 | 学習コスト |
|---|---|---|
| AUv3プラグイン | AUM/Loopy Pro/Logic Pro for iPadから呼べる | 中 |
| スタンドアロンiOSアプリ | ホスト依存しない、組み合わせ柔軟性は落ちる | 低〜中 |
| JUCEクロスプラットフォーム | Mac/Win/iPad全部対応、Serumに近い作り方 | 高 |

### 最終的な構成

**スタンドアロンiOSアプリ** で行く。JUCEは不要(オーバースペック)。

JUCEの存在意義(プラグイン形式抽象化・クロスプラットフォーム・GUI/DSPライブラリ)が、スタンドアロンiPad限定なら全部不要になる。GUIはSwiftUI/Metalの方がきれい。

### レイヤー構造

```
┌─────────────────────────┐
│   SwiftUI (Views)        │
├─────────────────────────┤
│   Swift (State/MIDI)     │
│   - CoreMIDI             │
│   - AVAudioEngine setup  │
├─────────────────────────┤
│   Obj-C++ Bridge         │
├─────────────────────────┤
│   C++ DSP Core           │
│   - Wavetable Oscillator │
│   - Voice manager        │
│   - Filters / Env / LFO  │
└─────────────────────────┘
```

DSPコアを純粋C++で独立させることで、Mac版/CLI版/Linux版に派生可能。テストもCLIで完結する。

---

## 4. オーディオエンジンの選択

### iOSのオーディオAPI階層

```
高レベル: AudioKit             ← Swift API、既製DSPノード豊富
中レベル: AVAudioEngine        ← Apple純正、ノードグラフ抽象
低レベル: AUAudioUnit          ← 単体DSPユニット、リアルタイム保証
最低レベル: Core Audio         ← Cの薄いAPI、ほぼ生
```

### 性能比較

| エンジン | 最小バッファ | 実測レイテンシ |
|---|---|---|
| Core Audio直 | 64フレーム可 | 〜3ms |
| AUAudioUnit | 64フレーム可 | 〜3ms |
| AVAudioEngine | 64フレーム可 | 〜3-5ms |
| AudioKit | 同上 | 〜3-5ms |

性能差はほぼない。AVAudioEngineは「ラクなのに性能はCore Audio直と変わらない」のがミソ。

### 採用: AUAudioUnitサブクラス + C++ DSPコア + AVAudioEngineでホスト

理由:

- パラメーター管理に `AUParameterTree` が使える(UI連携・オートメーションがラク)
- 将来AUv3化が**追加実装ほぼゼロ**で可能
- C++ DSPコアは独立してるのでMac版/CLI版に派生可能

### 避けたもの

- **Core Audio直書き**: 2026年に新規でやる理由がない
- **AudioKit**: 「自前ウェーブテーブルOSC作りたい」と相性が悪い。組み合わせは得意だが自作はやりにくい

---

## 5. DSPの鉄則: リアルタイムスレッドではアロケーション禁止

### なぜか

オーディオは「5.8msごとに次の256サンプル送れ」という厳しいリアルタイム要求がある。
1msでも遅れると音が途切れる(プチノイズ)。

- `new`/`malloc` → OSロック取得・ページフォルトのリスク
- 普段は動くが**時々ノイズが出る**になる → デバッグ地獄
- 最初から禁止ルールで書くのが結局ラク

### リアルタイムスレッドで禁止

- ❌ `new` / `delete` / `malloc` / `free`
- ❌ `std::vector::push_back` / `resize` / `emplace_back`
- ❌ `std::string` の操作
- ❌ `std::map` / `std::unordered_map` への挿入
- ❌ ファイルI/O、`printf`、ログ出力
- ❌ ミューテックスのロック取得
- ❌ Objective-Cメッセージ送信

### OK

- ✅ 事前確保済み配列への読み書き
- ✅ `std::array<T, N>`(サイズコンパイル時固定)
- ✅ `std::atomic` の読み書き(ロックフリー)
- ✅ 算術演算、`std::sin`、`std::pow` などの純粋関数
- ✅ 事前確保済みの `std::vector` の要素アクセス(`v[i]`)

### 設計パターン: プリアロケート

```cpp
class WavetableOscillator {
public:
    static constexpr int kMaxFrames = 256;
    static constexpr int kFrameSize = 2048;

    // コンストラクタで全部確保(メインスレッド、アロケOK)
    WavetableOscillator() {
        table_.resize(kMaxFrames * kFrameSize);
    }

    // メインスレッドから呼ぶ
    void loadWavetable(const float* data, int frames) {
        std::memcpy(table_.data(), data, frames * kFrameSize * sizeof(float));
        numFrames_ = frames;
    }

    // リアルタイムスレッド、アロケ一切なし
    float processSample() noexcept {
        int idx = static_cast<int>(phase_ * kFrameSize);
        float out = table_[currentFrame_ * kFrameSize + idx];
        phase_ += phaseIncrement_;
        if (phase_ >= 1.0f) phase_ -= 1.0f;
        return out;
    }

private:
    std::vector<float> table_;  // 一度確保したらサイズ変えない
    int numFrames_ = 0;
    int currentFrame_ = 0;
    float phase_ = 0.0f;
    float phaseIncrement_ = 0.0f;
};
```

ポイント:

- `std::vector` 自体は使ってOK、**サイズ変更しないだけ**
- リアルタイム関数には `noexcept` を付ける(例外もアロケを起こす)
- メインスレッド用関数とリアルタイム用関数を明確に分ける

### スレッド間通信: std::atomic

UI → DSPのパラメーター変更:

```cpp
class SynthEngine {
public:
    // UIスレッド
    void setCutoff(float hz) {
        cutoff_.store(hz, std::memory_order_relaxed);
    }

    // リアルタイムスレッド
    void process(float* out, int frames) noexcept {
        float currentCutoff = cutoff_.load(std::memory_order_relaxed);
        // ... DSP処理
    }

private:
    std::atomic<float> cutoff_ {1000.0f};
};
```

大きいデータ(ウェーブテーブル差し替え等)は `std::atomic<std::shared_ptr<T>>` パターン or ダブルバッファリング。

---

## 6. DSP的に押さえるべきポイント

複数オシレーターを重ねるシンセの肝:

- **ウェーブテーブル読み出し**: フレーム間補間 + サンプル間補間の2軸
- **アンチエイリアシング**: mipmap的に帯域制限したテーブルを複数解像度で持つ、BLEP/BLIT、内部オーバーサンプリングのいずれか
- **ボイス管理**: ポリフォニーごとに独立したオシレーター状態
- **ユニゾン**: 同一オシレーターをデチューンして複数並べる(Serumの売り)
- **モジュレーション**: LFO/Envelope → パラメーターのルーティング(地味に設計が重い)

---

## 7. テスタビリティ

DSPコアを純粋C++に切り出すと、iOSと独立してテストできる:

```cpp
// test_oscillator.cpp(CLIで動かす)
int main() {
    WavetableOscillator osc;
    std::vector<float> sineTable = generateSineTable(2048);
    osc.loadWavetable(sineTable.data(), 1);
    osc.setFrequency(440.0f, 48000.0f);

    std::vector<float> output(48000);
    for (int i = 0; i < 48000; i++) {
        output[i] = osc.processSample();
    }

    writeWav("test.wav", output);  // 耳で確認
    // または FFT してスペクトル確認
    return 0;
}
```

**DSPのバグはMacのCLIで全部潰してからiPadに乗せる**ワークフローが組める。
Xcodeでビルド回す手間が要らない、個人開発で本当に強い。

---

## 8. 推奨進め方

最初からSerumクローン狙うと挫折するので、段階的に:

1. C++で単純なウェーブテーブルOSCを1つ書く(CLIで生PCM出力、Pythonでスペクトル確認)
2. エイリアシング対策を入れる(mipmap or オーバーサンプリング)
3. AUAudioUnitサブクラスを立ち上げて上記DSPを載せる、CoreMIDIでノート入力
4. オシレーター複数化 + ユニゾン
5. フィルター、エンベロープ、LFO
6. UI(最初はホストのGenericUIで十分)

---

## 9. 安定動作とテスタビリティを両立する設計まとめ

1. **DSPコアは純粋C++ライブラリ**として独立(iOS依存ゼロ)
2. **リアルタイム関数は `noexcept` + アロケ禁止**
3. **メインスレッドAPIとリアルタイムAPIを明確に分離**
4. **UIとDSPの通信は `std::atomic` 中心**
5. **テストはCLIで書く**(WAV出力 + 必要ならPython FFT)
6. iOSアプリ側(Swift/AUAudioUnit)は**「C++コアを呼ぶ薄いラッパー」**にする

---

## 10. 参考資料

- **Ross Bencina "Real-time audio programming 101: time waits for nothing"** (2011)
  リアルタイムスレッドで何をしてはいけないかが端的にまとまっている。必読
- **Vital** (GitHub: `mtytel/vital`, GPL v3)
  ウェーブテーブルシンセの実装としてほぼ教科書
- **farbot** (GitHub, MIT)
  リアルタイム安全なFIFO・スレッド間通信の小さなC++ライブラリ。読むだけで勉強になる

---

## 11. 次のステップ

- 「サイン波1オシレーター → AVAudioEngineで鳴らす最小プロジェクト」を組む
- CMakeでC++コアをビルドし、Xcodeにstatic libとして組み込む構成
- もしくは先にC++ CLIだけで動かしてDSPの感覚を掴む
