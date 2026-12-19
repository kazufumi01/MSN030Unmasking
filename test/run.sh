#!/bin/bash
set -e
cd "$(dirname "$0")"
if [ -d "/Applications/Xcode.app/Contents/Developer" ]; then export DEVELOPER_DIR="/Applications/Xcode.app/Contents/Developer"; fi
cmake -B build -G "Unix Makefiles" -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_C_COMPILER=$(xcrun -f clang) -DCMAKE_CXX_COMPILER=$(xcrun -f clang++) \
  -DCMAKE_OSX_SYSROOT=$(xcrun --show-sdk-path) -DCMAKE_OSX_ARCHITECTURES=$(uname -m) \
  -DJUCE_PATH=$HOME/Documents/jpkplugins/JUCE
cmake --build build --config Release -j$(sysctl -n hw.ncpu)
./build/ProcTest_artefacts/Release/ProcTest | tee run.log
./build/UiTest_artefacts/Release/UiTest | tee ui.log
