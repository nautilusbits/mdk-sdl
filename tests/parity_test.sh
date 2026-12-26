#!/bin/sh
# The look kept while the port moves to RetroEng: every level's frames against a reference build's.
#   MDK_REFERENCE=<2.0.0's mdk-sdl> MDK=<this build's> sh tests/parity_test.sh [original|enhanced]
# Build the reference with the same toolchain: another compiler moves single pixels at edges.
# The original look may differ in LIMIT % of the pixels (tools/parity.py); the enhanced one's
# difference is only reported (its frames are left in $OUT to be looked at).
# No window: the game draws off screen and never takes the focus.
export MDK_HIDDEN=1
MDK=${MDK:-build/linux-x64/mdk-sdl}
LOOK=${1:-original}
OUT=${OUT:-${TMPDIR:-/tmp}/mdk_parity}/$LOOK
JOBS=${JOBS:-3}
LIMIT=${LIMIT:-0.05}
# The panorama at texel edges, seen in many mirrors at once, and the seams the reference draws over them
# (it stacked coplanar triangles by size, not in the original's order).
MIRROR_LIMIT=${MIRROR_LIMIT:-1.2}
PYTHON=${PYTHON:-python}
rm -rf "$OUT"
mkdir -p "$OUT/user"

# shot <mdk> <file> <options>: a user folder of its own (default settings), as shots run side by side.
shot() {
	BIN=$1
	FILE=$2
	shift 2
	mkdir -p "$FILE.user"
	MDK_USER_DIR="$FILE.user" timeout 60 "$BIN" --mute --$LOOK --screenshot="$FILE" "$@" > "$FILE.log" 2>&1
}

# pair <name> <options>: the same place from both builds.
pair() {
	NAME=$1
	shift
	shot "$MDK_REFERENCE" "$OUT/$NAME.ref.bmp" "$@"
	shot "$MDK" "$OUT/$NAME.new.bmp" "$@"
}

COUNT=0
queue() {
	pair "$@" &
	COUNT=$((COUNT + 1))
	[ $((COUNT % JOBS)) = 0 ] && wait
}

# Kurt breathes, the reference's stands on K_STILL's last frame: a moment he is on it too, by
# when he landed (level 3: a long landing).
breath() {
	case $1 in
	3) echo 2.3 ;;
	5 | 6) echo 2.06 ;;
	*) echo 2.03 ;;
	esac
}

# Each level's start, and places of features the engine lacks: mirrors, glass, a kept background,
# two arenas at a doorway.
for LEVEL in 3 4 5 6 7 8; do
	queue "level$LEVEL" --level=$LEVEL --wait=$(breath $LEVEL)
done
queue corridor --level=3 --at=-19,654,108 --wait=2.09
queue keep --level=3 --delay=0.5 --teleport=HMO_3,-49,1420,-965 --wait=2
# Glass drawn after mirrors; mirrors lying on black walls.
# (Not closer above the glass: the reference's near plane cuts it there.)
queue glass --level=3 --delay=0.3 --teleport=HMO_9,-139,2892,-288.5 --wait=0.3
queue mirrors --level=6 --delay=0.3 --teleport=OLYM_7,-2190.3,2867,-2857 --wait=0.5
# A bullet's camera shows the sky where the main view's background is black.
queue bullet --level=6 --at=-1840,-82,-623,180 --sniper=1,0 --sniper-fire --wait=2.2
wait

FAILED=0
for REF in "$OUT"/*.ref.bmp; do
	NAME=$(basename "$REF" .ref.bmp)
	NEW="$OUT/$NAME.new.bmp"
	if [ ! -s "$REF" ] || [ ! -s "$NEW" ]; then
		echo "  $NAME: FAILED (no frame)"
		FAILED=1
	else
		DIFF=$("$PYTHON" tools/parity.py "$REF" "$NEW") || DIFF=100
		ALLOWED=$LIMIT
		[ "$NAME" = mirrors ] && ALLOWED=$MIRROR_LIMIT
		if awk "BEGIN { exit !($DIFF <= $ALLOWED) }"; then
			echo "  $NAME: ok ($DIFF %)"
		else
			echo "  $NAME: differs ($DIFF %)"
			[ "$LOOK" = original ] && FAILED=1
		fi
	fi
done

[ $FAILED = 0 ] && echo PASSED && exit 0
echo FAILED
exit 1
