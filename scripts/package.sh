#!/bin/sh
# Zips the paks that scripts/build.sh staged, one zip per OS.
#
#   scripts/package.sh <stage> <dist>
#
# <stage>/<os>/Tools/<platform>/Time Control.pak for each target built (CI
# builds each target on its own runner and merges the stages first).

set -e
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
STAGE="$(cd "$1" && pwd)"
mkdir -p "$2"
DIST="$(cd "$2" && pwd)"

for os in minui nextui; do
	[ -d "$STAGE/$os" ] || continue
	name=MinUI; [ "$os" = nextui ] && name=NextUI
	cp "$ROOT/README.md" "$STAGE/$os/Time Control README.md"
	chmod +x "$STAGE/$os"/Tools/*/*.pak/*.sh "$STAGE/$os"/Tools/*/*.pak/*.elf
	ZIP="$DIST/Time Control ($name).zip"
	rm -f "$ZIP"
	(cd "$STAGE/$os" && zip -r -q -X "$ZIP" .)
	echo "Built $ZIP"
done
