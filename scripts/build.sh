#!/bin/sh
# Builds Time Control and packages it as zips to unzip onto the SD card.
#
#   scripts/build.sh [target...]
#
# A target is <os>-<platform>:
#   minui-trimuismart  TrimUI Smart, MinUI
#   minui-miyoomini    Miyoo Mini / Mini Plus, MinUI
#   nextui-tg5040      TrimUI Brick / Smart Pro, NextUI
# Default: all of them. Output: dist/Time Control (MinUI).zip and/or
# dist/Time Control (NextUI).zip, with Tools/<platform>/Time Control.pak for
# each platform built.
#
# Each target is built from the OS's own source at a fixed release, with
# Easier Saving's patch and then Time Control's changes applied, using the
# OS's own Docker toolchain:
#   MinUI:  github.com/shauninman/union-<platform>-toolchain (built locally)
#   NextUI: ghcr.io/loveretro/<platform>-toolchain (arm64 image)
#
# Needs: git, docker, curl, make, gcc, patch, python3, zip.

set -e

MINUI_TAG="${MINUI_TAG:-v20251127-1}"
NEXTUI_TAG="${NEXTUI_TAG:-v6.15.0}"
# Easier Saving (https://github.com/ProClifo/NextUI-Easier-Saving) also
# replaces minarch, and only one minarch can be in place, so Time Control's
# minarch includes Easier Saving's changes too. They follow Easier Saving's
# settings file; without it they are off and minarch behaves like stock.
# Its release must be built for the same MinUI/NextUI releases as above.
ES_REPO="${ES_REPO:-https://github.com/ProClifo/NextUI-Easier-Saving.git}"
ES_REF="${ES_REF:-627793e712f5d0f6368ad2fcc61e440182f7fb6e}"
# union-trimuismart-toolchain: its image has to be built specially, see below
TOOLCHAIN_REF="${TOOLCHAIN_REF:-1e7d5c7079f6df8b723aa4543f4dff6bff330632}"

TARGETS="${*:-minui-trimuismart minui-miyoomini nextui-tg5040}"
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
BUILD="$ROOT/build"
DIST="$ROOT/dist"
STAGE="$BUILD/stage"
PAK_NAME="Time Control.pak"
mkdir -p "$BUILD" "$DIST"
rm -rf "$STAGE"

# Easier Saving's source, for its patches
if [ ! -d "$BUILD/EasierSaving" ]; then
	git init -q "$BUILD/EasierSaving"
	git -C "$BUILD/EasierSaving" remote add origin "$ES_REPO"
fi
git -C "$BUILD/EasierSaving" fetch -q --depth 1 origin "$ES_REF"
git -C "$BUILD/EasierSaving" checkout -q -f FETCH_HEAD

# MinUI's union-trimuismart-toolchain image
#
# Its Debian 9 base can no longer download over HTTPS (its wget fails the TLS
# handshake with buildroot.org and other sites), so everything the toolchain
# build needs is downloaded here on the host first and copied into the image.
trimuismart_image() {
	IMAGE="$1"
	TC="$BUILD/toolchains/trimuismart"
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
}

for target in $TARGETS; do
	os="${target%%-*}"
	platform="${target#*-}"
	case "$os" in
		minui)  REPO=https://github.com/shauninman/MinUI.git; TAG="$MINUI_TAG" ;;
		nextui) REPO=https://github.com/LoveRetro/NextUI.git; TAG="$NEXTUI_TAG" ;;
		*) echo "unknown target $target" >&2; exit 1 ;;
	esac
	echo "== $target ($TAG)"

	# 1. Source at the release, with Easier Saving's patch, then Time
	#    Control's changes and sources. One tree per target: minarch's
	#    bundled dependencies don't rebuild cleanly across toolchains.
	SRC="$BUILD/src-$os-$TAG"
	if [ ! -d "$SRC" ]; then
		git clone -q --depth 1 --branch "$TAG" "$REPO" "$SRC"
	fi
	WS="$BUILD/$target"
	rm -rf "$WS"
	cp -R "$SRC" "$WS"
	git -C "$WS" apply --whitespace=nowarn "$BUILD/EasierSaving/patches/$os.patch"
	cp "$BUILD/EasierSaving/src/common/easiersaving.h" "$WS/workspace/all/common/"
	python3 "$ROOT/patches/apply-timecontrol.py" "$WS" "$os"
	cp "$ROOT/src/common/"timecontrol.[ch] "$ROOT/src/minarch/tc_minarch.c" "$WS/workspace/all/minarch/"
	mkdir -p "$WS/workspace/all/timecontrol"
	cp "$ROOT/src/tool/timecontrol_tool.c" "$ROOT/src/tool/makefile.$os" "$ROOT/src/common/"timecontrol.[ch] "$WS/workspace/all/timecontrol/"
	echo "$(git -C "$WS" rev-parse --short HEAD)+tc" > "$WS/workspace/hash.txt"

	# 2. Toolchain image
	if [ "$os" = "nextui" ]; then
		IMAGE="ghcr.io/loveretro/$platform-toolchain:latest"
		MAKE_LIBS="make -C ./$platform/libmsettings"
	else
		IMAGE="minui-$platform-toolchain"
		# every platform lib, some platform.c need more than libmsettings
		MAKE_LIBS="for lib in ./$platform/lib*/; do make -C \$lib || exit 1; done"
		if ! docker image inspect "$IMAGE" > /dev/null 2>&1; then
			if [ "$platform" = "trimuismart" ]; then
				trimuismart_image "$IMAGE"
			else
				TC="$BUILD/toolchains/$platform"
				[ -d "$TC" ] || git clone -q --depth 1 "https://github.com/shauninman/union-$platform-toolchain.git" "$TC"
				docker build -t "$IMAGE" "$TC"
			fi
		fi
	fi

	# 3. Compile minarch and the tool
	docker run --rm -v "$WS/workspace":/root/workspace \
		-e PLATFORM="$platform" -e UNION_PLATFORM="$platform" \
		"$IMAGE" /bin/bash -c ". ~/.bashrc && export PLATFORM=$platform UNION_PLATFORM=$platform && cd /root/workspace \
			&& $MAKE_LIBS \
			&& make -C ./all/minarch \
			&& make -C ./all/timecontrol -f makefile.$os"

	# 4. The pak, in the SD card's layout
	PAK="$STAGE/$os/Tools/$platform/$PAK_NAME"
	mkdir -p "$PAK"
	cp "$ROOT/pak/$PAK_NAME/"*.sh "$PAK/"
	cp "$WS/workspace/all/minarch/build/$platform/minarch.elf" "$PAK/"
	cp "$WS/workspace/all/timecontrol/build/$platform/timecontrol.elf" "$PAK/"
	echo "$os" > "$PAK/os.txt"
	chmod +x "$PAK/"*.sh "$PAK/"*.elf
done

sh "$ROOT/scripts/package.sh" "$STAGE" "$DIST"
