# Preset Save / Load

## 概要

シンセの全パラメータ状態を JSON ファイルに保存し、後で読み込み直せるようにする。iOS の Documents ディレクトリに保存し、UI 上の Picker で選択して呼び出す。

## モチベーション

現状の moire は一旦アプリを終了するとパラメータがすべてデフォルトに戻ってしまい、気に入ったサウンドを残せない。プリセット保存・読み込みがあれば、自作した音を共有したり時間を空けて触り直したりできるようになる。シンセとしての「使える感」が一段上がる。

## 想定スコープ

含むもの:

- 全 main thread パラメータの JSON serialization / deserialization
  - ADSR (attack / decay / sustain / release)
  - Filter (cutoff / resonance / type)
  - Filter Env (attack / decay / sustain / release / depth)
  - Unison (count / detune / spread)
  - LFO (rate / waveform / depth / destination)
  - Multi-osc (osc1/2 detune / level / frame position、osc2 enabled)
  - 選択中の wavetable ファイル名
- 保存先: iOS `Documents/Presets/` ディレクトリ
- UI: Preset GroupBox に「Save」ボタン + 名前入力 + 「Load」Picker + 「Delete」ボタン
- バンドル付属のファクトリープリセット (1-2 個)

含まないもの:

- iCloud 同期 / Files.app への export
- バージョニング (パラメータが増減した場合のマイグレーション機構)
- プリセットのタグ / カテゴリ分け / お気に入り
- MIDI program change 経由のプリセット切替

## 設計上の論点

- **JSON schema**:
  ```json
  {
    "version": 1,
    "name": "preset name",
    "params": {
      "adsr": { "attack": 0.005, ... },
      "filter": { "cutoff": 20000, ... },
      ...
    },
    "wavetable": "sine_to_saw"
  }
  ```
  `version` キーを必ず入れて将来のマイグレーション余地を残す
- **保存タイミング**: 「Save」ボタン押下のみ。自動保存はしない
- **Load 時の wavetable の扱い**: ファイル名で再ロードを試み、ファイルがなければ internal sine にフォールバック + エラーメッセージ
- **UI**: Picker + テキスト入力フィールド。SwiftUI で実装するなら sheet ベースのモーダル or インライン
- **新規パラメータ追加時のマイグレーション**: `version` を見て古い preset には新規パラメータをデフォルト値で埋める処理が必要 (まず v1 だけ書いて、後から v2 マイグレーションを足す)
- **削除確認 dialog**: 誤操作防止

## 関連

- 後続のすべての proposal: パラメータが増えるたびに JSON schema を拡張する必要がある
- Macro knobs (proposed): macro 設定も preset に含めるべき
- Mod matrix (proposed): matrix の routing も preset に含める
- 先行例: Serum 2 / Vital のプリセット形式 (より複雑だが基本構造は同じ)

## ステータス

proposed
