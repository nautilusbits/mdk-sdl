#!/bin/sh
# Mods (docs/modding.md): --export-assets writes the game's textures, 2D images and models; a mod
# made of exported files (LEVEL3's H1_ textures all one other texture, the HUD panel as the skull,
# the grunt's model as exported) changes the enhanced look, never the original; the console lists
# it and what it replaced; switched off (settings or --mod) it changes nothing; zipped it's the
# same (a folder of its name wins).
# Run from the project folder after `./build.sh linux-x64 mdk`: sh tests/mods_test.sh
# No window: the game draws off screen and never takes the focus.
export MDK_HIDDEN=1
MDK=${MDK:-build/linux-x64/mdk-sdl}
OUT_DIR=${TMPDIR:-/tmp}/mdk_mods
EXPORT=$OUT_DIR/export
PLAIN=$OUT_DIR/plain
MODDED=$OUT_DIR/modded
MOD=$MODDED/mods/swap
ZIPPED=$OUT_DIR/zipped
FAILED=0

check() {
	if [ "$2" = 0 ]; then
		echo "  $1: ok"
	else
		echo "  $1: FAILED"
		FAILED=1
	fi
}

# expect <name> <pattern>: $OUT has a line matching the pattern.
expect() {
	echo "$OUT" | grep -q -- "$2"; check "$1" $?
}

# shot <user folder> <file> <options>: a screenshot of LEVEL3 by the grunts.
shot() {
	USER_DIR=$1
	FILE=$2
	shift 2
	OUT=$(MDK_USER_DIR="$USER_DIR" timeout 60 "$MDK" --mute --level=3 --at=-15,140,135,90 --wait=0.5 --screenshot="$FILE" "$@" 2>&1)
	[ -s "$FILE" ]
}

# pack <zip> <dir> <folder>: <folder> of <dir> zipped (zip, else Python's zipfile).
pack() {
	if command -v zip > /dev/null; then
		(cd "$2" && zip -qr "$1" "$3")
	else
		(cd "$2" && python3 -m zipfile -c "$1" "$3")
	fi
}

rm -rf "$OUT_DIR"
mkdir -p "$PLAIN" "$MOD/textures/LEVEL3" "$MOD/images" "$MOD/models/LEVEL3"

echo "export"
OUT=$(timeout 120 "$MDK" --export-assets="$EXPORT" 2>&1)
expect "summary" "^Exported to .*: [0-9]* textures, [0-9]* images, [0-9]* models"
[ -s "$EXPORT/textures/LEVEL3/H1_FLR.png" ]; check "a texture" $?
[ -s "$EXPORT/textures/LEVEL3/K_RUN_0.png" ]; check "Kurt's frame" $?
[ -s "$EXPORT/images/LEVEL3/SC_STAT.png" ]; check "the HUD's panel" $?
[ -s "$EXPORT/images/FONTBIG.png" ]; check "a font" $?
[ -s "$EXPORT/images/LEVEL3/SKY.png" ]; check "a sky" $?
[ -s "$EXPORT/images/LEVEL6/MIRRORSKY.png" ]; check "a mirrors' sky" $?
[ -s "$EXPORT/models/LEVEL3/XG.glb" ]; check "the grunt's model" $?
[ -s "$EXPORT/models/KURT.glb" ]; check "the fall's Kurt" $?

for FILE in "$EXPORT"/textures/LEVEL3/H1_*.png; do
	cp "$EXPORT/textures/LEVEL3/H4_MUD.png" "$MOD/textures/LEVEL3/$(basename "$FILE")"
done
cp "$EXPORT/images/LEVEL3/SKULL.png" "$MOD/images/SC_STAT.png"
cp "$EXPORT/models/LEVEL3/XG.glb" "$MOD/models/LEVEL3/"
printf 'name=Swap\npriority=0\n' > "$MOD/mod.txt"

echo "enhanced look"
shot "$PLAIN" "$OUT_DIR/plain.bmp" --enhanced; check "screenshot" $?
shot "$MODDED" "$OUT_DIR/modded.bmp" --enhanced --console="mods"; check "modded screenshot" $?
! cmp -s "$OUT_DIR/plain.bmp" "$OUT_DIR/modded.bmp"; check "the mod changes it" $?
expect "loaded" "^Mods: mods 1: [0-9]* images, 1 models"
expect "console: the mod" "^Swap (swap) on, priority 0"
expect "console: the model" "^models: XG"
expect "console: the panel" "^images: .*SC_STAT"

echo "original look"
shot "$PLAIN" "$OUT_DIR/plain_original.bmp" --original; check "screenshot" $?
shot "$MODDED" "$OUT_DIR/modded_original.bmp" --original; check "modded screenshot" $?
cmp -s "$OUT_DIR/plain_original.bmp" "$OUT_DIR/modded_original.bmp"; check "the mod changes nothing" $?

echo "switched off"
shot "$MODDED" "$OUT_DIR/none.bmp" --enhanced --mod=nothing; check "screenshot" $?
expect "unknown mod named" "^No mod nothing in "
cmp -s "$OUT_DIR/plain.bmp" "$OUT_DIR/none.bmp"; check "--mod: as without" $?
echo "mod.swap=Off" > "$MODDED/settings.cfg"
shot "$MODDED" "$OUT_DIR/off.bmp" --enhanced; check "screenshot" $?
cmp -s "$OUT_DIR/plain.bmp" "$OUT_DIR/off.bmp"; check "settings: as without" $?
# The console draws over the frame: a shot of its own.
shot "$MODDED" "$OUT_DIR/console.bmp" --enhanced --console="mods"; check "screenshot" $?
expect "console: off" "^Swap (swap) off"

echo "zipped"
# The mod's folder zipped (one top folder holding mod.txt, as zip tools make it): as the folder.
mkdir -p "$ZIPPED/mods"
pack "$ZIPPED/mods/swap.zip" "$MODDED/mods" swap; check "zip" $?
shot "$ZIPPED" "$OUT_DIR/zipped.bmp" --enhanced; check "screenshot" $?
expect "loaded" "^Mods: mods 1: [0-9]* images, 1 models"
# The folder (off in its settings) on for this run; no console (its log differs).
shot "$MODDED" "$OUT_DIR/folder.bmp" --enhanced --mod=swap; check "folder screenshot" $?
cmp -s "$OUT_DIR/folder.bmp" "$OUT_DIR/zipped.bmp"; check "as the folder" $?
# A folder of the zip's name wins over it.
mkdir -p "$ZIPPED/mods/swap"
printf 'name=Folder\n' > "$ZIPPED/mods/swap/mod.txt"
shot "$ZIPPED" "$OUT_DIR/both.bmp" --enhanced --console="mods"; check "screenshot" $?
expect "the folder wins" "^Mod swap: the folder wins over swap.zip"
expect "console: the folder" "^Folder (swap) on"

echo "huge image"
# A PNG the decoder takes and the GPU's texture limit doesn't: the game goes on with its own texture.
HUGE="$OUT_DIR/huge"
mkdir -p "$HUGE/mods/huge/textures/LEVEL3"
printf 'name=Huge\n' > "$HUGE/mods/huge/mod.txt"
"${PYTHON:-python3}" - "$HUGE/mods/huge/textures/LEVEL3/H1_FLR.png" << 'EOF'
import struct, sys, zlib
SIDE = 8192
def chunk(kind, data):
    return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data))
header = struct.pack(">IIBBBBB", SIDE, SIDE, 8, 6, 0, 0, 0)
rows = zlib.compress(bytes((SIDE * 4 + 1) * SIDE), 1)
open(sys.argv[1], "wb").write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", header) + chunk(b"IDAT", rows) + chunk(b"IEND", b""))
EOF
check "a huge PNG" $?
shot "$HUGE" "$OUT_DIR/huge.bmp" --enhanced; check "screenshot" $?

echo "sky"
# LEVEL6 with its two skies swapped: other above, other in the mirrors; the original look keeps them.
SKY=$OUT_DIR/sky/mods/sky/images/LEVEL6
mkdir -p "$SKY"
printf 'name=Sky\n' > "$OUT_DIR/sky/mods/sky/mod.txt"
mirrors() {
	rm -f "$2"
	MDK_USER_DIR=$1 timeout 60 "$MDK" --mute --level=6 --delay=0.3 --teleport=OLYM_7,-2190.3,2867,-2857 --wait=0.5 --screenshot="$2" $3 > /dev/null 2>&1
	[ -s "$2" ]
}
cp "$EXPORT/images/LEVEL6/MIRRORSKY.png" "$SKY/SKY.png"
mirrors "$PLAIN" "$OUT_DIR/sky_plain.bmp" --enhanced; check "screenshot" $?
mirrors "$OUT_DIR/sky" "$OUT_DIR/sky_modded.bmp" --enhanced; check "modded" $?
! cmp -s "$OUT_DIR/sky_plain.bmp" "$OUT_DIR/sky_modded.bmp"; check "the sky changes" $?
rm "$SKY/SKY.png"
cp "$EXPORT/images/LEVEL6/SKY.png" "$SKY/MIRRORSKY.png"
mirrors "$OUT_DIR/sky" "$OUT_DIR/sky_mirrors.bmp" --enhanced; check "modded mirrors" $?
! cmp -s "$OUT_DIR/sky_plain.bmp" "$OUT_DIR/sky_mirrors.bmp"; check "the mirrors change" $?
mirrors "$PLAIN" "$OUT_DIR/sky_plain.bmp" --original; check "original" $?
mirrors "$OUT_DIR/sky" "$OUT_DIR/sky_modded.bmp" --original; check "original, modded" $?
cmp -s "$OUT_DIR/sky_plain.bmp" "$OUT_DIR/sky_modded.bmp"; check "original: kept" $?

echo "fall's Kurt"
# One mesh on bones named as parts (KURT.glb) replaces him in the enhanced look only; one whose
# image is larger than the GPU takes, or that is broken, leaves the original.
fall() {
	OUT=$(MDK_USER_DIR="$OUT_DIR/$1" timeout 60 "$MDK" --mute --fall=3 --wait=6 --screenshot="$OUT_DIR/$1.bmp" $2 2>&1)
	[ -s "$OUT_DIR/$1.bmp" ]
}

for M in kurt kurt_huge kurt_broken; do
	mkdir -p "$OUT_DIR/$M/mods/$M/models"
	printf 'name=Kurt\n' > "$OUT_DIR/$M/mods/$M/mod.txt"
done
"${PYTHON:-python3}" - "$OUT_DIR" "$HUGE/mods/huge/textures/LEVEL3/H1_FLR.png" << 'EOF'
import json, struct, sys
def glb(path, png):
    positions = struct.pack("<9f", -2, 0, 0, 2, 0, 0, 0, 0, 4)
    joints = bytes([0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0])
    weights = struct.pack("<12f", *[1, 0, 0, 0] * 3)
    parts = [positions, joints, weights] + ([png + bytes(-len(png) % 4)] if png else [])
    views, at = [], 0
    for p in parts:
        views.append({"buffer": 0, "byteOffset": at, "byteLength": len(p)})
        at += len(p)
    root = {"asset": {"version": "2.0"}, "scene": 0, "scenes": [{"nodes": [0, 1, 2]}],
        "nodes": [{"name": "SUIT", "mesh": 0, "skin": 0}, {"name": "CHEST"}, {"name": "HEAD"}],
        "skins": [{"joints": [1, 2]}],
        "meshes": [{"primitives": [{"attributes": {"POSITION": 0, "JOINTS_0": 1, "WEIGHTS_0": 2}, "material": 0}]}],
        "materials": [{"name": "SUIT", "pbrMetallicRoughness": {"baseColorTexture": {"index": 0}} if png else {}}],
        "accessors": [{"bufferView": 0, "componentType": 5126, "count": 3, "type": "VEC3"},
            {"bufferView": 1, "componentType": 5121, "count": 3, "type": "VEC4"},
            {"bufferView": 2, "componentType": 5126, "count": 3, "type": "VEC4"}],
        "bufferViews": views, "buffers": [{"byteLength": at}]}
    if png:
        root["textures"] = [{"source": 0}]
        root["images"] = [{"bufferView": 3, "mimeType": "image/png"}]
    text = json.dumps(root).encode()
    text += b" " * (-len(text) % 4)
    data = b"".join(parts)
    open(path, "wb").write(struct.pack("<4sII", b"glTF", 2, 28 + len(text) + len(data))
        + struct.pack("<I4s", len(text), b"JSON") + text + struct.pack("<I4s", len(data), b"BIN\0") + data)
folder = sys.argv[1] + "/%s/mods/%s/models/KURT.glb"
glb(folder % ("kurt", "kurt"), None)
glb(folder % ("kurt_huge", "kurt_huge"), open(sys.argv[2], "rb").read())
open(folder % ("kurt_broken", "kurt_broken"), "wb").write(b"glTF broken")
EOF
check "three models" $?
fall kurt --enhanced; check "enhanced" $?
expect "replaced" "^Mods: fall's Kurt replaced"
fall kurt --original; check "original" $?
! echo "$OUT" | grep -q "fall's Kurt"; check "original: kept" $?
# Pause, Options, Graphics: the look's first there; the fall goes on under it.
LOOK=Menu.Back@3,Menu.Down@3.2,Menu.Accept@3.4,Menu.Down@3.6,Menu.Accept@3.8,Menu.Accept@4
fall kurt "--enhanced --press=$LOOK"; check "look changed in the pause menu" $?
expect "back to the original" "^Mods: fall's Kurt back to the original"
fall kurt_huge --enhanced; check "huge image" $?
expect "huge image: kept" "^Mods: fall's Kurt kept"
fall kurt_broken --enhanced; check "broken file" $?
expect "broken file: named" "^Mod model .*KURT"

echo "levels' Kurt"
# KURT_LEVEL.glb: a skin with the sprite's animations. Those it lacks, a file without any, and the
# original look keep the sprite.
mkdir -p "$OUT_DIR/level/mods/level/models" "$OUT_DIR/still/mods/still/models"
"${PYTHON:-python3}" - "$OUT_DIR" << 'EOF'
import json, struct, sys
def glb(path, clip):
    times = struct.pack("<2f", 0, 1 / 24)
    parts = [struct.pack("<9f", 0, 0, -2, 0, 0, 2, 0, 4, 0), bytes(12), struct.pack("<12f", *[1, 0, 0, 0] * 3), times,
        struct.pack("<6f", 0, 0, 0, 0, 1, 0)]
    views, at = [], 0
    for p in parts:
        views.append({"buffer": 0, "byteOffset": at, "byteLength": len(p)})
        at += len(p)
    root = {"asset": {"version": "2.0"}, "scene": 0, "scenes": [{"nodes": [0, 1]}],
        "nodes": [{"name": "SUIT", "mesh": 0, "skin": 0}, {"name": "CHEST"}], "skins": [{"joints": [1]}],
        "meshes": [{"primitives": [{"attributes": {"POSITION": 0, "JOINTS_0": 1, "WEIGHTS_0": 2}}]}],
        "accessors": [{"bufferView": 0, "componentType": 5126, "count": 3, "type": "VEC3"},
            {"bufferView": 1, "componentType": 5121, "count": 3, "type": "VEC4"},
            {"bufferView": 2, "componentType": 5126, "count": 3, "type": "VEC4"},
            {"bufferView": 3, "componentType": 5126, "count": 2, "type": "SCALAR"},
            {"bufferView": 4, "componentType": 5126, "count": 2, "type": "VEC3"}],
        "bufferViews": views, "buffers": [{"byteLength": at}]}
    if clip:
        root["animations"] = [{"name": clip, "samplers": [{"input": 3, "output": 4}],
            "channels": [{"sampler": 0, "target": {"node": 1, "path": "translation"}}]}]
    text = json.dumps(root).encode()
    text += b" " * (-len(text) % 4)
    data = b"".join(parts)
    open(path, "wb").write(struct.pack("<4sII", b"glTF", 2, 28 + len(text) + len(data))
        + struct.pack("<I4s", len(text), b"JSON") + text + struct.pack("<I4s", len(data), b"BIN\0") + data)
glb(sys.argv[1] + "/level/mods/level/models/KURT_LEVEL.glb", "K_STILL")
glb(sys.argv[1] + "/still/mods/still/models/KURT_LEVEL.glb", None)
EOF
check "two models" $?
shot "$OUT_DIR/level" "$OUT_DIR/level.bmp" --enhanced; check "enhanced" $?
expect "replaced" "^Mods: Kurt replaced"
! cmp -s "$OUT_DIR/plain.bmp" "$OUT_DIR/level.bmp"; check "standing: the model" $?
shot "$PLAIN" "$OUT_DIR/walk.bmp" --enhanced --walk=1; check "running without the mod" $?
shot "$OUT_DIR/level" "$OUT_DIR/level_walk.bmp" --enhanced --walk=1; check "running with it" $?
cmp -s "$OUT_DIR/walk.bmp" "$OUT_DIR/level_walk.bmp"; check "no K_RUN in it: the sprite" $?
shot "$OUT_DIR/level" "$OUT_DIR/level_original.bmp" --original; check "original" $?
! echo "$OUT" | grep -q "Kurt replaced"; check "original: kept" $?
shot "$OUT_DIR/still" "$OUT_DIR/still.bmp" --enhanced; check "a file without animations" $?
! echo "$OUT" | grep -q "Kurt replaced"; check "without animations: kept" $?

[ $FAILED = 0 ] && echo PASSED && exit 0
echo FAILED
exit 1
