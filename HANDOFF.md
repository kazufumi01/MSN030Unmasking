- 2026-12-19 16:30 追記：v0.1.10（+0.0.1 済）。OTHER 中にスペアナへ相手の EQ カーブ・ノードをアンバーで表示（ドラッグ可）。Mac universal ビルド・test ALL OK（ProcTest／UiTest U2c〜h 追加）・auval 合格・導入済み。スクショ ローカルの _out 画像（msn030_final6_*）。リリースは v0.1.10 手順（packaging/mac、Actions build-win.yml）。Windows・他DAW未確認。

- 2026-12-19 追記：仕様ズレ二巡目。v0.1.4（+0.0.1 済）。MISSION を番号付き手順リスト（15px・操作名太字・最大4手順）に。ダイヤルを GAIN=中/FREQ・Q=小に統一。TRACK 時は JUDGE 欄に「TRACK では判定できません。DEMO に戻してください。」を常時表示（AUTO 切替後も同じ）。11px 未満の文字を解消、補助文字の透明度を引き上げ（4.5:1以上）。状態：ビルド（Mac ネイティブ）・test ALL OK・auval 合格・導入済み。共通部品は jpk-lab-core 0.1.19（JpkFlat.h: StepList / splitSteps / boldTerms、ArcKnob::setDialSize）。Windows 未確認。
# HANDOFF — 作業の現在地（MSN030Unmasking）

<!-- 受け取るAIはまずこのファイルと SPEC.md / DECISIONS.md を読むこと。
     作業を終えるAIは、下の「現在地」を更新してから離れること。 -->

## 現在地（手動/AI更新欄）
- 2026-12-21 追記：版は CMakeLists.txt（+0.0.1 済）。表示用スペアナを判定用と分離（判定は不変）。VU を 300 ms 型に。 ユーザー承認で commit・push・Release。DAW 実機と Windows 実機は未確認。
- 2026-12-20 追記（Claude）：v0.1.13（+0.0.1 済）。スタンドアローンでマイク入力が効かない問題の対策：CMake に MICROPHONE_PERMISSION_ENABLED/TEXT を追加、build.sh でスタンドアローンを ad-hoc 署名（未署名だと TCC が InvalidCode と判定し許可が出ない。MSN010 で解決を実機確認済み）。Mac ネイティブビルド・auval 合格・導入済み。この製品のスタンドアローンの実機入力は未確認。未コミット・push しない。
- 2026-12-20 追記：0.1.12（+0.0.1 済）。JpkFlat.h の boldTerms のヒープ破壊（範囲外書き込み）を修正（jpk-lab-core 0.1.22 と同じ最小パッチ。JpkFlat.h の他の差分は未同期）。ビルド・auval（Ms30）合格・導入済み、ProcTest／UiTest ALL OK。DAW 実機は未確認。
- 最終更新：2026-12-19 20:50
- 0.1.11（+0.0.1 済）：VU 針下の数値だけをピークホールドに変更（Source/VuHold.h。上昇は即時、1.5 秒保持後に 10 dB/s で下降、表示更新は約10 Hz、針の値を下回らない）。UiTest V1〜V7 追加、ProcTest/UiTest ALL OK、auval 合格、Mac 導入済み（0.1.11）。Ableton 実機未確認。
- バージョン：0.1.9（+0.0.1 済）。0.1.9＝相手が選べない不具合の原因修正・診断パネル／ログ・VU（スケールのみ拡大、数値の平滑）。jpk-lab-core は 0.1.20 のまま（JpkFlat.h の drawFlatVU を幾何のみ拡大に修正。jpk-lab-core と MSN030 の ThirdParty の両方、未コミット。scale=1 は従来と同一）。
- ビルド・確認：Mac universal ビルド成功、test ALL OK（ProcTest 50件・新規 UiTest 25件）、auval 合格、VST3/AU 導入済み（0.1.9、署名検証 OK）。DAW 実機（Ableton）・Windows は未確認。コミット・push は未実施。
- 済んだこと（0.1.9）：原因＝一覧の行の CustomComponent が isTriggeredAutomatically=false（クリックが無視される）。UiTest で修正前に再現（行 100/102 が NOT pressable、OFF/SIDE-CHAIN の通常行は押せる）→ true に直して全合格。メニューのコールバックは SafePointer 化（エディタ破棄後は何もせずログだけ）。診断パネル（バージョン表記 Shift+クリック、COPY／SHOW LOG FILE／CLOSE）とログ ~/Library/Logs/JPK/MSN030.log。VU は目盛り数字を弧の外側、線・文字は 0.1.7 の大きさ、数値は 0.5 秒平滑・約3 Hz。スクショ ローカルの _out 画像（msn030_final5_*）。
- 次にやること：ユーザーが Ableton で 0.1.9 を試す。まだ選べなければ診断パネルの COPY 内容（または MSN030.log）をもらって切り分け。選べたら DAW 実機確認の残り（トラック名、かぶり判定のしきい値、REF のオートメーション記録）。コミット・push・リリースはユーザー確認後。
- 注意：テストのプロセスは前面アプリになれない（リモート実行中）。JUCE は前面でないとメニューを約10 ms で閉じるため、UiTest／ShotTest はボタンの onClick を同期で呼んでから、開いたメニューの項目を JUCE の押下アクション（クリックと同じ triggerCurrentlyHighlightedItem）で押す。テストはログファイルに書かない（unm_diag::log().fileOn=false。U4c の1行だけ確認用に書く）。
- 同一プロセス内のインスタンスだけが見える（VST3 と AU は別の名簿。診断パネルの registry addr で確認できる）。

- 2026-12-19 追記：0.1.8：相手の選択が効かない不具合。コード上の原因＝相手の stamp が 1.5 秒より古い（DAW 停止・無音・トラック休止）と、スペクトル・重なり判定が「相手なし」と同じ扱いになっていた（一覧自体は全登録インスタンスを出していた）。修正：選択は常に保持し、状態 refState（1=鳴っている／2=無信号・最後のスペクトルを保持／3=閉じた・差し替え）を Reading に追加。世代(gen)が変わった時だけ解除（別インスタンスへの誤接続を防ぐ。refGen）。nInst は登録数。READOUT・GUIDE・見出しに理由表示（"No other MSN030 in this process / mixed formats"、NO SIGNAL、CLOSED）。テスト T5a〜i 追加（全PASS）。実機 DAW でどの仮説が当たりかは未確認（VST3/AU 混在の可能性も残る）。VU：drawFlatVU に scale 引数（既定1.0、他製品は不変。core 0.1.20 のローカル変更）。保存キー refMode・識別子は不変。ref の選択は保存されない（スロット番号が再起動で変わるため。従来どおり）。
## 作業ログ（自動スナップショット・直近3件保持）
<!-- handoff.sh とライフサイクルフックがここを自動更新する。手で消さない。 -->
<!-- AUTO-SNAPSHOT-START -->
### スナップショット 2026-12-17 20:30
- CMake VERSION: `（CMakeLists.txt なし）`
- Git管理: なし（直近更新ファイル上位5件）:
<!-- AUTO-SNAPSHOT-END -->

- 2026-12-17 追記：v0.1.2 を GitHub Release v0.1.2 で公開（Mac pkg/zip、Windows exe/zip は Actions 成功）。サイトに掲載済み。次：DAW 実機（サイドチェイン・複数インスタンス）と Windows 実機の確認。
