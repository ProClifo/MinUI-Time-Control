#!/bin/sh
# Run at boot from MinUI's auto.sh (and by install.sh). Puts the Time
# Control build of minarch (the emulator frontend every game runs in) over
# the stock one with a bind mount: nothing in .system is modified, and
# removing the auto.sh line and rebooting restores stock MinUI.
#
# What it does is logged to .userdata/trimuismart/logs/timecontrol-boot.txt

PAK_DIR="$(cd "$(dirname "$0")" && pwd)"
TARGET="$SYSTEM_PATH/bin/minarch.elf"
LOG="${LOGS_PATH:-/tmp}/timecontrol-boot.txt"

{
	echo "--- $(date) boot.sh"
	echo "pak: $PAK_DIR"
	echo "target: $TARGET"

	if [ ! -f "$PAK_DIR/minarch.elf" ]; then
		echo "missing $PAK_DIR/minarch.elf"
		exit 0
	fi
	if [ ! -f "$TARGET" ]; then
		echo "missing $TARGET"
		exit 0
	fi

	if grep -q " $TARGET " /proc/mounts; then
		echo "already mounted"
	else
		mount -o bind "$PAK_DIR/minarch.elf" "$TARGET"
		echo "mount exit code: $?"
	fi

	grep "minarch" /proc/mounts
	ls -l "$PAK_DIR/minarch.elf" "$TARGET"
	if ! command -v cmp > /dev/null 2>&1; then
		echo "cmp not available, can't compare files"
	elif cmp -s "$PAK_DIR/minarch.elf" "$TARGET"; then
		echo "active: $TARGET is the Time Control build"
	else
		echo "NOT ACTIVE: $TARGET is not the Time Control build"
	fi
} >> "$LOG" 2>&1
