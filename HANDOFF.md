# HANDOFF — 作業の現在地（MSN030Unmasking）

<!-- 受け取るAIはまずこのファイルと SPEC.md / DECISIONS.md を読むこと。
     作業を終えるAIは、下の「現在地」を更新してから離れること。 -->

## 現在地（手動/AI更新欄）
- 最終更新：2026-12-17（Claude）
- バージョン：0.1.2（0.1.2＝インスタンス名の文字化け修正）（参照スペクトラム追加。サイドチェイン／別インスタンス）／jpk-lab-core 0.1.12（EqCore.h・SpectrumAnalyzer.h は MSN040 のコミット 887ab66 に同梱されて push 済み。tools/test_eq は未コミット）
- ビルド・確認：Mac（Intel）`./build.sh --native` 成功、AU/VST3 を ~/Library/Audio/Plug-Ins へ導入、auval 合格（aufx Ms30 Jpkl）。`test/run.sh` ALL OK（素通しビット一致、4ミッション×5スタイルで開始は不合格・答えは合格）。画面は `test/shots.sh` で確認。DAW 実機（サイドチェイン経路、別インスタンスの共有）・Windows は未確認。
- 済んだこと：v0.1.1 参照スペクトラム（test T1b〜T1e 合格、導入・auval 合格）、core 追加、DSP、ミッション4件、スペクトラムとノード操作の画面、My Mix ガイド、SPEC/DECISIONS。
- 次にやること：DAW 実機で耳の確認（かぶり帯域の妥当性・数値）、packaging（MSN040 を流用）、git 初期化・コミット・push・リリース（ユーザー確認後）。
- 注意：コミット・push は未実施（毎回ユーザー確認）。ノブの周波数表示が「100.0」形式（kHz 省略表示は未対応）。

## 作業ログ（自動スナップショット・直近3件保持）
<!-- handoff.sh とライフサイクルフックがここを自動更新する。手で消さない。 -->
<!-- AUTO-SNAPSHOT-START -->
### スナップショット 2026-12-17 20:30
- CMake VERSION: `（CMakeLists.txt なし）`
- Git管理: なし（直近更新ファイル上位5件）:
<!-- AUTO-SNAPSHOT-END -->

- 2026-12-17 追記（Claude）：v0.1.2 を GitHub Release v0.1.2 で公開（Mac pkg/zip、Windows exe/zip は Actions 成功）。サイトに掲載済み。次：DAW 実機（サイドチェイン・複数インスタンス）と Windows 実機の確認。
