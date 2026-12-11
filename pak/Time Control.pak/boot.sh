#!/bin/sh
# Run at boot from MinUI's auto.sh. Puts the Time Control build of minarch
# (the emulator frontend every game runs in) over the stock one with a bind
# mount: nothing in .system is modified, and removing the auto.sh line and
# rebooting restores stock MinUI.

PAK_DIR="$(cd "$(dirname "$0")" && pwd)"
TARGET="$SYSTEM_PATH/bin/minarch.elf"

[ -f "$PAK_DIR/minarch.elf" ] || exit 0
[ -f "$TARGET" ] || exit 0
grep -q " $TARGET " /proc/mounts && exit 0

mount -o bind "$PAK_DIR/minarch.elf" "$TARGET"
