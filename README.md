# Mix Study Note 030 Unmasking（Equalizer）— by Johan Plus Kei

**無料配布中 / Free.** VST3 / AU / Standalone（Mac: Apple Silicon / Intel、Windows 64bit）

トラック同士の周波数のかぶり（マスキング）を見つけて、EQ で除いて居場所を分ける練習プラグインです。4バンドのEQ（ローシェルフ・ピーク×2・ハイシェルフ）と、2つのトラックのスペクトラム、かぶり帯域の表示、判定つきミッションで学べます。
Practise finding where two tracks overlap in frequency and clearing the overlap with an EQ. A 4-band EQ, a spectrum of both tracks, an overlap display and judged missions.

[![MSN030 Unmasking](docs/msn030_v0.1.0_lesson_3-3.png)](https://github.com/kazufumi01/MSN030Unmasking/releases/latest)

3-3 低中域のにごり：リードとベース / Low-mid mud: lead and bass

- 対応する Study Note / Study note: 初級 6 空間EQ（棲み分け）/ Basic 6 (making room with EQ)
- 使い方：ミッションを選び、EQ を動かして［判定する］。［答え合わせ］で目標が分かります。グラフのノードはドラッグで周波数とゲイン、ホイールで Q、ダブルクリックで 0 dB。数値の上下ドラッグでも値を変えられます（Shift で細かく）。
  Pick a mission, set the EQ, press **Judge**; **Reveal** shows the target. In the graph, drag a node for frequency and gain, use the wheel for Q, double-click to reset. Drag a number up/down to change it (Shift = fine).
- **自分の曲 / My Mix**（DAW の既定）：自分のトラックに挿して、そのままEQとして使えます（判定・点数なし）。**REFERENCE** で、サイドチェイン入力または同じ DAW 内の別の MSN030 の信号を、スペクトラムに重ねて見られます。**練習 / Lessons** に切り替えるとミッションが始まります。
  **My Mix** (default in a DAW): a real EQ on your own track (no score). **REFERENCE** overlays the side-chain input, or the input of another MSN030 in the same DAW, on the spectrum. Switch to **Lessons** for the missions.
- ダウンロード / Download: [Releases](https://github.com/kazufumi01/MSN030Unmasking/releases/latest)
  - Mac（macOS 11+、AU / VST3 / Standalone）：`*-mac.pkg` インストーラー、または `*-mac.zip`（手動。zip 内の HOW_TO_INSTALL.txt を参照）
    Mac: `*-mac.pkg` installer, or `*-mac.zip` for manual install (see HOW_TO_INSTALL.txt).
  - Windows（10 / 11 64bit、VST3 / Standalone）：`*-win64.exe` インストーラー、または `*-win64.zip`（手動）
    Windows: `*-win64.exe` installer, or `*-win64.zip` for manual install.
- Mac 版は未公証です。pkg を開いて止められたら「システム設定 › プライバシーとセキュリティ」の「このまま開く」を押してください（macOS 14 以前は pkg を右クリック › 開く）。
  Mac builds are not notarized: if the pkg is blocked, click **Open Anyway** in System Settings › Privacy & Security (macOS 14 or earlier: right-click the pkg › Open).
- **Windows 版は実機で動作未検証です**（自動ビルド、コード署名なし。「PC が保護されました」→「詳細情報」→「実行」）。不具合は Issues へ。
  **The Windows build is untested on real hardware** (automated build, not code-signed). Please report problems via Issues.
- **DAW 実機（Ableton Live など）での動作確認は未実施です**（Mac の AU は auval 合格まで）。サイドチェイン入力と、複数インスタンス間の参照も DAW 実機では未確認です。
  **Real-DAW testing has not been done yet** (the Mac AU passes auval). The side-chain input and the cross-instance reference are untested in a real DAW.

Mix Study Note シリーズは、番号順に立ち上げていくと卓の信号の流れどおりに MIX が進むように並べています（… → 025 Dynamic Cleanup → 030 Unmasking → 040 Dynamics → …）。
The Mix Study Note numbers follow the console signal flow, so opening them in order walks you through a mix.

- 学習ノート / Study notes: https://kazufumi01.github.io/
- 日本語での解説はブログで → [jpk.seesaa.net](https://jpk.seesaa.net/) / Japanese tutorials on my blog: [jpk.seesaa.net](https://jpk.seesaa.net/)

© 2026 Johan Plus Kei, Kazufumi Nishida. 無料で使えますが、無断の再配布・販売はできません（同梱の license.txt）。
Free to use; please do not redistribute or sell (see license.txt). Uses JUCE and the VST3 SDK; VST is a trademark of Steinberg Media Technologies GmbH.

---

## 開発メモ / Development
- ビルド：`./build.sh`（`--native` で手元のアーキテクチャのみ、`--no-copy` でプラグインフォルダへコピーしない）
- テスト：`test/run.sh`、画面確認：`test/shots.sh`
- 配布 zip：`packaging/mac/build_zip.sh MSN030Unmasking "MSN030 Unmasking" MSN030-Unmasking <ver>`
- インストーラー（Mac）：`packaging/mac/build_pkg.sh MSN030Unmasking "MSN030 Unmasking" MSN030-Unmasking <ver> com.jpk.msn030`
- Windows：Actions の「Build Windows」を手動実行（release_tag に `v<ver>` で Release に添付）
- 仕様は SPEC.md、経緯は DECISIONS.md、現在地は HANDOFF.md
- 共通コード：ThirdParty/jpk-lab-core（jpk-lab-core/tools/vendor.sh で同期。ここでは編集しない）
