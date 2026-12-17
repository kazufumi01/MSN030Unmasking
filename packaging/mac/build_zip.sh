#!/bin/zsh
# Mix Study Note プラグインの Mac 用「手動インストール」zip を作る（Mix Balance Lab の手順と同じ）
# 使い方： packaging/mac/build_zip.sh <ターゲット名> "<製品名>" <出力名> <バージョン>
#   例： packaging/mac/build_zip.sh MSN030Unmasking "MSN030 Unmasking" MSN030-Unmasking 0.1.2
# 出力：dist/<出力名>-<ver>-mac.zip（中身：.component / .vst3 / .app / HOW_TO_INSTALL.txt / license.txt）
set -e
cd "$(dirname "$0")/../.."
TARGET="$1"; NAME="$2"; BASE="$3"; VERSION="$4"
[ -n "$TARGET" ] && [ -n "$NAME" ] && [ -n "$BASE" ] && [ -n "$VERSION" ] || { echo "引数が足りません"; exit 1; }
ART="build/${TARGET}_artefacts/Release"
DIR="build/zip/${BASE}-${VERSION}-mac"
OUT="dist/${BASE}-${VERSION}-mac.zip"
[ -d "$DIR" ] && rm -r "build/zip/${BASE}-${VERSION}-mac"
mkdir -p "$DIR" dist
ditto "$ART/AU/$NAME.component"   "$DIR/$NAME.component"
ditto "$ART/VST3/$NAME.vst3"      "$DIR/$NAME.vst3"
ditto "$ART/Standalone/$NAME.app" "$DIR/$NAME.app"
for b in "$DIR/$NAME.component" "$DIR/$NAME.vst3" "$DIR/$NAME.app"; do
  xattr -cr "$b"
  codesign --force --deep --sign - "$b"
done
sed "s/__NAME__/$NAME/g" packaging/mac/resources/license.txt > "$DIR/license.txt"
sed "s/__NAME__/$NAME/g" packaging/manual/README-mac.txt > "$DIR/HOW_TO_INSTALL.txt"
[ -f "$OUT" ] && rm "$OUT"
ditto -c -k --sequesterRsrc --keepParent "$DIR" "$OUT"
echo "作成：$OUT"
