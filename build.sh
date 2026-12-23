#!/bin/sh
# ./build.sh <platform> [targets...]   platform: linux-x64 | linux-arm64 | win-x64 | osx-arm64 | osx-x64
# MDK_RETROENG_SDK: the unpacked RetroEng SDK of that platform, whose toolchain then builds the game;
# without it only the core and formats layers and their tests are built.
# MDK_BUILD_DIR overrides the build folder (default build/<platform>): parallel builds need their own.
# CI (.github/workflows/build.yml): CMAKE and NINJA name the tools, MDK_NATIVE=1 builds with the
# host's compiler (no toolchain file), MDK_CMAKE_ARGS adds options (-DDXC=..., -DSPIRV_CROSS=...).
set -e
P=${1:-linux-x64}; shift || true
T=/work/.toolchain/android-sdk/cmake/3.31.6/bin
CMAKE=${CMAKE:-$T/cmake}
NINJA=${NINJA:-$T/ninja}
NINJA=$(command -v "$NINJA" || echo "$NINJA")  # CMake wants a path
TC=cmake/toolchains/$P.cmake
if [ -n "$MDK_RETROENG_SDK" ]; then
  # The engine's zig: its C++ library must be the game's.
  TC=$MDK_RETROENG_SDK/share/RetroEng/cmake/toolchains/zig.cmake
  case $P in
    win-x64) export RETROENG_ZIG_TARGET=x86_64-windows-gnu ;;
    linux-x64) export RETROENG_ZIG_TARGET=x86_64-linux-gnu.2.28 ;;
  esac
  MDK_CMAKE_ARGS="-DMDK_RETROENG_SDK=$MDK_RETROENG_SDK $MDK_CMAKE_ARGS"
fi
if [ "$MDK_NATIVE" = 1 ]; then
  TC=
fi
cd "$(dirname "$0")"
B=${MDK_BUILD_DIR:-build/$P}
[ -f $B/build.ninja ] || $CMAKE -S . -B $B -G Ninja -DCMAKE_MAKE_PROGRAM=$NINJA \
  ${TC:+-DCMAKE_TOOLCHAIN_FILE=$TC} -DCMAKE_BUILD_TYPE=${BUILD_TYPE:-Release} $MDK_CMAKE_ARGS > /dev/null
$CMAKE --build $B -j$(nproc 2>/dev/null || sysctl -n hw.ncpu) ${1:+--target "$@"}
