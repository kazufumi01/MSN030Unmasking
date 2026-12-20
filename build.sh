#!/bin/bash
# ./build.sh [--no-copy] [--native]  (--native: このMacのアーキテクチャだけ＝試作用に速い)
set -e
cd "$(dirname "$0")"
if [ -d "/Applications/Xcode.app/Contents/Developer" ]; then export DEVELOPER_DIR="/Applications/Xcode.app/Contents/Developer"; fi
COPY=ON; ARCH="arm64;x86_64"
for a in "$@"; do
  [ "$a" = "--no-copy" ] && COPY=OFF
  [ "$a" = "--native" ] && ARCH="$(uname -m)"
done
cmake -B build -G "Unix Makefiles" -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_C_COMPILER=$(xcrun -f clang) -DCMAKE_CXX_COMPILER=$(xcrun -f clang++) \
  -DCMAKE_OSX_SYSROOT=$(xcrun --show-sdk-path) \
  -DCMAKE_OSX_ARCHITECTURES="$ARCH" -DUNM_COPY_AFTER_BUILD=$COPY \
  -DJUCE_PATH=$HOME/Documents/jpkplugins/JUCE
cmake --build build --config Release -j$(sysctl -n hw.ncpu)
# JUCE adds moduleinfo.json after signing the VST3, which breaks the seal. Re-sign (ad hoc) so DAWs accept it.
for b in build/MSN030Unmasking_artefacts/Release/VST3/*.vst3 build/MSN030Unmasking_artefacts/Release/AU/*.component; do
  [ -e "$b" ] && codesign --force --deep -s - "$b"
done
# standalone は未署名だと TCC が InvalidCode と判定しマイク許可が出ない。ad-hoc 署名する
for a in build/*_artefacts/Release/Standalone/*.app; do [ -e "$a" ] && codesign --force --deep -s - "$a"; done
exit 0
