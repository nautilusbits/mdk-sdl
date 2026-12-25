#!/bin/sh
# Builds the release executables and packages them, each with RetroEng's and astcenc's licences:
#   win-x64   ─► mdk-win-x64.zip        (mdk-sdl.exe)
#   linux-x64 ─► mdk-linux-x64.tar.gz   (mdk-sdl, icon.png)
#   osx-arm64 ─► mdk-osx-arm64.zip      (mdk-sdl, icon.png)
#   android   ─► mdk-android.apk        (copied when android/ built one)
# Into build/publish/. Usage: MDK_RETROENG_SDK=<the platform's SDK> tools/publish.sh <platform>
set -e
cd "$(dirname "$0")/.."
OUT=build/publish
PLATFORMS=${*:?a platform, e.g. win-x64}
SDK=${MDK_RETROENG_SDK:?the unpacked RetroEng SDK of the platform}
NOTICES="LICENSE.txt THIRD-PARTY-NOTICES.txt"
mkdir -p $OUT

for P in $PLATFORMS; do
  BUILD_TYPE=Release ./build.sh $P mdk
  B=build/$P
  S=$OUT/$P
  rm -rf $S && mkdir -p $S

  EXE=mdk-sdl; ICON=icon.png
  case $P in
    win-*) EXE=mdk-sdl.exe; ICON= ;;
  esac
  cp $B/$EXE ${ICON:+assets/$ICON} $S/
  mkdir $S/retroeng
  for N in $NOTICES; do
    cp "$SDK/$N" $S/retroeng/
  done
  mkdir $S/astcenc
  cp third_party/astcenc/LICENSE.txt $S/astcenc/

  case $P in
    # Packed on Windows too: the game stays executable, no user's name inside.
    linux-*) tar --owner=0 --group=0 --numeric-owner --mode=755 -czf $OUT/mdk-$P.tar.gz -C $S $EXE $ICON retroeng astcenc ;;
    *) (cd $S && rm -f ../mdk-$P.zip && zip -qr ../mdk-$P.zip $EXE $ICON retroeng astcenc) ;;
  esac
done

# The Android APK (built separately in android/), if there is one.
APK=$(find android -path '*/build/outputs/apk/*' -name '*.apk' 2>/dev/null | sort | tail -n 1)
if [ -n "$APK" ]; then
  cp "$APK" $OUT/mdk-android.apk
fi

ls -la $OUT
