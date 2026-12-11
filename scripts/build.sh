#!/bin/sh
# Builds Time Control for the TrimUI Smart (MinUI platform "trimuismart")
# using MinUI's own Docker toolchain, and packages it as a zip to copy onto
# the SD card.
#
#   scripts/build.sh            build + package into dist/
#
# Needs: git, docker. The first run builds the toolchain image, which takes
# a long time (it compiles a full buildroot); later runs reuse it.

set -e

MINUI_TAG="${MINUI_TAG:-v20251127-1}"
TOOLCHAIN_REF="${TOOLCHAIN_REF:-1e7d5c7079f6df8b723aa4543f4dff6bff330632}"
IMAGE="trimuismart-toolchain"
PLATFORM="trimuismart"

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
BUILD="$ROOT/build"
DIST="$ROOT/dist"
mkdir -p "$BUILD" "$DIST"

# 1. MinUI source at the release Time Control was written against, with the
#    minarch patch and the tool sources dropped into its workspace.
if [ ! -d "$BUILD/MinUI" ]; then
	git clone --depth 1 --branch "$MINUI_TAG" https://github.com/shauninman/MinUI.git "$BUILD/MinUI"
fi
cd "$BUILD/MinUI"
git checkout -q -- .
git apply "$ROOT/patches/minarch-timecontrol.patch"
cp "$ROOT/src/common/timecontrol.c" "$ROOT/src/common/timecontrol.h" workspace/all/minarch/
mkdir -p workspace/all/timecontrol
cp "$ROOT/src/tool/timecontrol_tool.c" "$ROOT/src/tool/makefile" \
   "$ROOT/src/common/timecontrol.c" "$ROOT/src/common/timecontrol.h" workspace/all/timecontrol/
echo "$MINUI_TAG+tc" > workspace/hash.txt

# 2. Toolchain image
if ! docker image inspect "$IMAGE" > /dev/null 2>&1; then
	if [ ! -d "$BUILD/toolchain" ]; then
		git clone https://github.com/shauninman/union-trimuismart-toolchain.git "$BUILD/toolchain"
	fi
	git -C "$BUILD/toolchain" checkout -q "$TOOLCHAIN_REF"
	docker build -t "$IMAGE" "$BUILD/toolchain"
fi

# 3. Compile
docker run --rm -v "$BUILD/MinUI/workspace":/root/workspace "$IMAGE" /bin/bash -c '
	set -e
	. ~/.bashrc
	cd /root/workspace/'"$PLATFORM"'/libmsettings && make
	cd /root/workspace/all/minarch && make
	cd /root/workspace/all/timecontrol && make
'

# 4. Package: the zip mirrors the SD card layout
STAGE="$BUILD/stage"
PAK="$STAGE/Tools/$PLATFORM/Time Control.pak"
rm -rf "$STAGE"
mkdir -p "$PAK"
cp "$ROOT/pak/Time Control.pak/"*.sh "$PAK/"
cp "$BUILD/MinUI/workspace/all/minarch/build/$PLATFORM/minarch.elf" "$PAK/"
cp "$BUILD/MinUI/workspace/all/timecontrol/build/$PLATFORM/timecontrol.elf" "$PAK/"
chmod +x "$PAK/"*.sh "$PAK/"*.elf
cp "$ROOT/README.md" "$STAGE/TimeControl-README.md"

ZIP="$DIST/TimeControl-$PLATFORM-minui-$MINUI_TAG.zip"
rm -f "$ZIP"
(cd "$STAGE" && zip -r -q "$ZIP" .)
echo "Built $ZIP"
