- 2026-12-19 追記（Claude）：仕様ズレ二巡目。v0.1.4（+0.0.1 済）。MISSION を番号付き手順リスト（15px・操作名太字・最大4手順）に。ダイヤルを GAIN=中/FREQ・Q=小に統一。TRACK 時は JUDGE 欄に「TRACK では判定できません。DEMO に戻してください。」を常時表示（AUTO 切替後も同じ）。11px 未満の文字を解消、補助文字の透明度を引き上げ（4.5:1以上）。状態：ビルド（Mac ネイティブ）・test ALL OK・auval 合格・導入済み。共通部品は jpk-lab-core 0.1.19（JpkFlat.h: StepList / splitSteps / boldTerms、ArcKnob::setDialSize）。コミット・push 未実施。スクショ: ~/Developer/_design/out/msn*_final2_*.png。Windows 未確認。
# HANDOFF — 作業の現在地（MSN030Unmasking）

<!-- 受け取るAIはまずこのファイルと SPEC.md / DECISIONS.md を読むこと。
     作業を終えるAIは、下の「現在地」を更新してから離れること。 -->

## 現在地（手動/AI更新欄）
- 最終更新：2026-12-19（Claude）
- バージョン：0.1.7（+0.0.1 済。0.1.5=Role に Drum Bus (Loop) 追加、0.1.6=かぶり自動判定・アドバイス・インスタンス一覧、0.1.7=REF タブのリモート操作・APPLY/UNDO）。jpk-lab-core は 0.1.20（MyMix.h の Role 末尾に DrumBus。MSN030 の ThirdParty だけ反映、他製品は未同期）。
- ビルド・確認：Mac universal ビルド成功、test ALL OK（T4a〜T4p 追加）、auval 合格、VST3/AU 導入済み。DAW 実機（Ableton で複数インスタンス）・Windows は未確認。コミット・push は未実施。
- 済んだこと：Role に Drum Bus (Loop)（index 9）。My Mix で、リファレンス（サイドチェイン or 別インスタンス）とのかぶり帯域を自動判定（Source/Overlap.h：平滑化なし FFT の 1/3 oct 帯域エネルギー → 帯域ごとの「活動度」の同時性 min(A,B) を約4秒平均）。アドバイス表は Source/Advice.h（文言・適用先・dB を直せる）。3インスタンス以上は全組み合わせから上位3組を表示。参照メニューはインスタンス一覧（番号・Role・トラック名・サムネイル）。EQ パネルに THIS / REF タブ（別インスタンスの EQ を遠隔操作、オートメーション記録）、APPLY / UNDO。
- 次にやること：DAW 実機で、(1) ホストがトラック名（updateTrackProperties）を渡すか (2) 実際の曲でかぶり判定としきい値（Overlap.h の定数）(3) REF 操作がオートメーションに記録されるか、を確認。ヘルプ文言の調整。コミット・push・リリースはユーザー確認後。
- 注意：同一プロセス内のインスタンスだけが見える（別プロセスで動かすホストでは REF 不可。READOUT に「No other MSN030 in this process」）。サイドチェイン相手の Role は参照メニューの SIDE-CHAIN ROLE で指定。テストのスクショでは OS のポップアップを取れないため、Role メニュー画像は手描き合成。

## 作業ログ（自動スナップショット・直近3件保持）
<!-- handoff.sh とライフサイクルフックがここを自動更新する。手で消さない。 -->
<!-- AUTO-SNAPSHOT-START -->
### スナップショット 2026-12-17 20:30
- CMake VERSION: `（CMakeLists.txt なし）`
- Git管理: なし（直近更新ファイル上位5件）:
<!-- AUTO-SNAPSHOT-END -->

- 2026-12-17 追記（Claude）：v0.1.2 を GitHub Release v0.1.2 で公開（Mac pkg/zip、Windows exe/zip は Actions 成功）。サイトに掲載済み。次：DAW 実機（サイドチェイン・複数インスタンス）と Windows 実機の確認。
