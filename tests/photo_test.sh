#!/bin/sh
# Photo mode on level 3, from the pause menu (after Options): "fire" saves a PNG of the frame in the
# user folder's photos, "sniper" hides Kurt, Back returns to the game. The level stands still
# meanwhile.
# Run from the project folder after `./build.sh linux-x64 mdk`: sh tests/photo_test.sh
# No window: the game draws off screen and never takes the focus.
export MDK_HIDDEN=1
MDK=${MDK:-build/linux-x64/mdk-sdl}
OUT_DIR=${TMPDIR:-/tmp}
SHOT=$OUT_DIR/mdk_photo.bmp
MDK_USER_DIR=$OUT_DIR/mdk_photo_user
export MDK_USER_DIR
PHOTOS=$MDK_USER_DIR/photos
rm -rf "$MDK_USER_DIR"
FAILED=0
# No save: Quick load is greyed out, Down skips it.
OPEN=Menu.Back@1,Menu.Down@1.1,Menu.Down@1.2,Menu.Down@1.3,Menu.Accept@1.4

check() {
	if [ "$2" = 0 ]; then
		echo "  $1: ok"
	else
		echo "  $1: FAILED"
		FAILED=1
	fi
}

run() {
	timeout 60 "$MDK" --mute --level=3 --screenshot="$SHOT" "$@" 2>&1
}

OUT=$(run --profile --press=$OPEN,Fire@2,Sniper@2.2,Fire@2.4,Menu.Back@3 --wait=1.5)
echo "$OUT" | grep -q "^Photo mode$"; check "opens from the pause menu" $?
[ "$(echo "$OUT" | grep -c '^Photo saved: ')" = 2 ]; check "two photos saved" $?
! echo "$OUT" | grep -q "^Profile [2-9]s"; check "the level stands still" $?
[ "$(ls "$PHOTOS"/*.png 2>/dev/null | wc -l)" = 2 ]; check "both files there" $?
[ -z "$(ls "$PHOTOS"/*.bmp 2>/dev/null)" ]; check "no bitmaps left" $?
FIRST=$(ls "$PHOTOS"/*.png | head -n 1)
[ "$(od -An -tx1 -N4 "$FIRST" | tr -d ' \n')" = 89504e47 ]; check "a PNG" $?
ls "$PHOTOS"/*.png | { read -r A; read -r B; ! cmp -s "$A" "$B"; }; check "Kurt hidden in the second" $?

OUT=$(run --press=$OPEN,Menu.Back@2 --wait=1.5)
echo "$OUT" | grep -q "^Kurt at"; check "Back returns to the game" $?

# "photos" is a file: nothing can be written there, the game goes on.
rm -rf "$MDK_USER_DIR"
mkdir -p "$MDK_USER_DIR"
: > "$PHOTOS"
OUT=$(run --press=$OPEN,Fire@2,Menu.Back@2.5 --wait=1.5)
echo "$OUT" | grep -q "^Can't save "; check "a photo that can't be saved is reported" $?
echo "$OUT" | grep -q "^Kurt at"; check "and the game goes on" $?

rm -rf "$MDK_USER_DIR"
[ $FAILED = 0 ] && echo PASSED && exit 0
echo FAILED
exit 1
