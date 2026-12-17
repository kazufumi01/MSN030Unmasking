#!/bin/zsh
# Mix Study Note プラグインの Mac 用インストーラー（.pkg）を作る
# 使い方： packaging/mac/build_pkg.sh <ターゲット名> "<製品名>" <出力名> <バージョン> <識別子>
#   例： packaging/mac/build_pkg.sh CleanupLab "MSN020 Cleanup" MSN020-Cleanup 0.2.9 com.jpk.cleanuplab
# 出力：dist/<出力名>-<ver>-mac.pkg
#   AU → /Library/Audio/Plug-Ins/Components、VST3 → /Library/Audio/Plug-Ins/VST3、Standalone → /Applications
# ※ 署名・公証なし（Apple Developer Program 未加入）。中身のバンドルはアドホック署名
set -e
cd "$(dirname "$0")/../.."
TARGET="$1"; NAME="$2"; BASE="$3"; VERSION="$4"; ID="$5"
[ -n "$TARGET" ] && [ -n "$NAME" ] && [ -n "$BASE" ] && [ -n "$VERSION" ] && [ -n "$ID" ] || { echo "引数が足りません"; exit 1; }
ART="build/${TARGET}_artefacts/Release"
WORK="build/pkg/${BASE}"
OUT="dist/${BASE}-${VERSION}-mac.pkg"

rm -rf "$WORK"; mkdir -p "$WORK"/{au,vst3,app,res} dist

# 1) ステージング（拡張属性を消し、アドホック署名をかけ直す）
ditto "$ART/AU/$NAME.component"   "$WORK/au/$NAME.component"
ditto "$ART/VST3/$NAME.vst3"      "$WORK/vst3/$NAME.vst3"
ditto "$ART/Standalone/$NAME.app" "$WORK/app/$NAME.app"
for b in "$WORK/au/$NAME.component" "$WORK/vst3/$NAME.vst3" "$WORK/app/$NAME.app"; do
  xattr -cr "$b"
  codesign --force --deep --sign - "$b"
done

# 2) 既存の同名バンドルへの「再配置」を防ぐ（これがないと別の場所に入ることがある）
for d in au vst3 app; do
  pkgbuild --analyze --root "$WORK/$d" "$WORK/$d.plist" >/dev/null
  /usr/libexec/PlistBuddy -c "Delete :0:BundleIsRelocatable" "$WORK/$d.plist" 2>/dev/null || true
  /usr/libexec/PlistBuddy -c "Add :0:BundleIsRelocatable bool false" "$WORK/$d.plist"
done

# 3) コンポーネントごとの pkg（AU だけ postinstall で AU キャッシュを更新）
pkgbuild --root "$WORK/au"   --component-plist "$WORK/au.plist" \
  --identifier "$ID.au"   --version "$VERSION" \
  --install-location "/Library/Audio/Plug-Ins/Components" \
  --scripts packaging/mac/scripts "$WORK/au.pkg"
pkgbuild --root "$WORK/vst3" --component-plist "$WORK/vst3.plist" \
  --identifier "$ID.vst3" --version "$VERSION" \
  --install-location "/Library/Audio/Plug-Ins/VST3" "$WORK/vst3.pkg"
pkgbuild --root "$WORK/app"  --component-plist "$WORK/app.plist" \
  --identifier "$ID.app"  --version "$VERSION" \
  --install-location "/Applications" "$WORK/app.pkg"

# 4) 選択式インストーラーにまとめる（製品名・版をテンプレートへ差し込む）
subst() { sed -e "s/@NAME@/$NAME/g" -e "s/@VERSION@/$VERSION/g" -e "s/@ID@/$ID/g" -e "s/__NAME__/$NAME/g" "$1" > "$2"; }
subst packaging/mac/distribution.xml          "$WORK/distribution.xml"
subst packaging/mac/resources/welcome.html    "$WORK/res/welcome.html"
subst packaging/mac/resources/license.txt     "$WORK/res/license.txt"
productbuild --distribution "$WORK/distribution.xml" \
  --resources "$WORK/res" \
  --package-path "$WORK" "$OUT"

echo "作成：$OUT"
