# Proposals

検討段階の機能仕様を 1 機能 1 ファイルで管理する場所です。

## 役割分担

| 場所 | 中身 | タイミング |
|---|---|---|
| `docs/proposals/` | 構想・議論中の機能仕様。decide 前の論点や tradeoff を列挙する | 着手前 |
| `docs/superpowers/plans/` | 着手決定後の実装プラン。タスクごとに TDD / commit 単位で分解 | 着手直前 |
| `CHANGE.md` | main にマージされた機能のサマリ | マージ後 |

流れ: proposal → plan → 実装 → CHANGE 追記。proposal が rejected になった場合はファイルを残しつつ `## ステータス` を `rejected` に更新する。

## ファイル名規則

- kebab-case
- 機能カテゴリでプレフィックスを揃える (例: `effects-delay.md` / `effects-chorus.md`)
- 1 ファイル 1 機能。複数機能をまたぐ場合は別ファイルに切る

## テンプレート

```markdown
# 機能名

## 概要
1-2 段落で「何を提供するか」

## モチベーション
なぜやるか、どんな問題を解決するか、どんなユースケースを開くか

## 想定スコープ
- 含むもの
- 含まないもの (別 proposal に切り分け)

## 設計上の論点
- decide すべき open questions
- 候補と tradeoff

## 関連
- 依存する他の proposal / 既存機能
- 参考にしている既存シンセや先行実装

## ステータス
proposed | accepted | in-progress | done | rejected
```
