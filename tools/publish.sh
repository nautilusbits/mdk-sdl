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

# The Android APK (built separately in android/), if there is one: only the real app, release signed.
# A bench build has the same file name but another id, the debug key and takes any app's options.
APK=android/app/build/outputs/apk/standard/release/app-standard-release.apk
APP_ID=io.github.nemo22.mdk
# The phones' ABI (an x86_64 build has the same name), this version, and the key every release is signed with.
APP_ABI="native-code: 'arm64-v8a'"
APP_CODE="versionCode='$(sed -n 's/^ *versionCode = //p' android/app/build.gradle.kts | tr -d '\r')'"
APP_CERT=b188739b90339d308f185976eb31a963ea4ec1fc5a97e41d485fd7f49fb4088c
rm -f $OUT/mdk-android.apk
if [ -f "$APK" ]; then
  TOOLS=$(ls -d "${ANDROID_HOME:?the Android SDK, to check the APK}"/build-tools/* | sort -V | tail -n 1)
  BADGING=$("$TOOLS/aapt2" dump badging "$APK")
  SIGNER=$(java -jar "$TOOLS/lib/apksigner.jar" verify --print-certs "$APK")
  for WANTED in "package: name='$APP_ID' $APP_CODE" "$APP_ABI" "$APP_CERT"; do
    case "$BADGING$SIGNER" in
      *"$WANTED"*) ;;
      *) echo "$APK: no $WANTED" >&2; exit 1 ;;
    esac
  done
  case "$BADGING" in
    *application-debuggable*) echo "$APK is a debug build" >&2; exit 1 ;;
  esac
  cp "$APK" $OUT/mdk-android.apk
fi

ls -la $OUT
