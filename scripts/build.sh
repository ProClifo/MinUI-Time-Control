#!/bin/sh
# Builds Time Control for the TrimUI Smart (MinUI platform "trimuismart")
# using MinUI's own Docker toolchain, and packages it as a zip to copy onto
# the SD card.
#
#   scripts/build.sh            build + package into dist/
#
# Needs: git, docker, curl, make, gcc, patch. The first run builds the toolchain image, which takes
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

# 2. Toolchain image (MinUI's union-trimuismart-toolchain)
#
# Its Debian 9 base can no longer download over HTTPS (its wget fails the TLS
# handshake with buildroot.org and other sites), so everything the toolchain
# build needs is downloaded here on the host first and copied into the image.
if ! docker image inspect "$IMAGE" > /dev/null 2>&1; then
	TC="$BUILD/toolchain"
	SUPPORT="$TC/support"
	BUILDROOT="buildroot-2016.05"
	if [ ! -d "$TC" ]; then
		git clone https://github.com/shauninman/union-trimuismart-toolchain.git "$TC"
	fi
	git -C "$TC" checkout -q -f "$TOOLCHAIN_REF"

	if [ ! -f "$SUPPORT/$BUILDROOT.tar.gz" ]; then
		curl -fL --retry 3 -o "$SUPPORT/$BUILDROOT.tar.gz" "https://buildroot.org/downloads/$BUILDROOT.tar.gz"
	fi

	# Same buildroot, patches and config as the image will use, only to
	# download every source package (`make source`).
	if [ ! -f "$SUPPORT/dl/.complete" ]; then
		rm -rf "$BUILD/buildroot-src"
		mkdir -p "$BUILD/buildroot-src"
		tar -xf "$SUPPORT/$BUILDROOT.tar.gz" -C "$BUILD/buildroot-src"
		(
			cd "$BUILD/buildroot-src/$BUILDROOT"
			patch -p1 < "$SUPPORT/libpng12.patch"
			patch -p1 < "$SUPPORT/sdl_mixer.patch"
			cp "$SUPPORT/trimuismart.config" .config
			make olddefconfig > /dev/null
			make BR2_DL_DIR="$SUPPORT/dl" source
		)
		touch "$SUPPORT/dl/.complete"
	fi

	# Use the downloaded copies instead of wget.
	sed -i 's|^wget https://buildroot.org/downloads/.*|# downloaded on the host by Time Control scripts/build.sh|' "$SUPPORT/build-toolchain.sh"
	sed -i 's|^cp ~/trimuismart.config ./.config$|&\nmv ~/dl ./dl|' "$SUPPORT/build-toolchain.sh"
	grep -q '^mv ~/dl ./dl$' "$SUPPORT/build-toolchain.sh"

	docker build -t "$IMAGE" "$TC"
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
