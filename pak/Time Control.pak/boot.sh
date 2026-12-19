#!/bin/sh
# Bind-mounts the Time Control build of minarch (the emulator frontend every
# game runs in) over the system one. Nothing in .system is changed.
# Run at boot (MinUI: from auto.sh, NextUI: from a boot hook), before each
# game on NextUI (pre-launch hook), and by install.sh when the tool opens.
#
# Easier Saving bind-mounts its own minarch at boot too, and runs first (its
# block is at the top of auto.sh; its NextUI hook sorts first). Time
# Control's minarch includes Easier Saving's changes, so it is mounted on
# top and both keep working. Easier Saving's launcher is left alone.
#
# What it does is logged to .userdata/<platform>/logs/timecontrol-boot.txt

PAK_DIR="$(cd "$(dirname "$0")" && pwd)"
TARGET="$SYSTEM_PATH/bin/minarch.elf"
PATCHED="$PAK_DIR/minarch.elf"
TC_DIR="$USERDATA_PATH/timecontrol"
STOCK="$TC_DIR/minarch.elf.stock" # the OS's own minarch, to notice updates
LOG="${LOGS_PATH:-/tmp}/timecontrol-boot.txt"

same() {
	if command -v cmp > /dev/null 2>&1; then
		cmp -s "$1" "$2"
	else
		[ "$(md5sum < "$1")" = "$(md5sum < "$2")" ]
	fi
}

is_mounted() {
	grep -q " $TARGET " /proc/mounts
}

is_timecontrol() {
	grep -q "Time for a break" "$1"
}

# Already in place: nothing to do or log (this runs before every game on NextUI).
[ -f "$PATCHED" ] && [ -f "$TARGET" ] && same "$PATCHED" "$TARGET" && exit 0

{
	echo "--- $(date) boot.sh"

	if [ ! -f "$PATCHED" ] || [ ! -f "$TARGET" ]; then
		echo "missing $PATCHED or $TARGET"
		exit 0
	fi

	# Look at the file underneath: take off any Time Control mount, and also
	# Easier Saving's (Time Control's minarch includes its changes).
	tries=0
	while is_mounted && [ $tries -lt 10 ]; do
		umount "$TARGET" || break
		tries=$((tries + 1))
	done
	[ $tries -gt 0 ] && echo "unmounted $tries minarch mount(s)"

	mkdir -p "$TC_DIR"

	# The previous Time Control version copied its minarch over the system
	# one. Put the original back.
	if is_timecontrol "$TARGET"; then
		if [ -f "$STOCK" ] && ! is_timecontrol "$STOCK"; then
			cp "$STOCK" "$TARGET.tmp" && mv -f "$TARGET.tmp" "$TARGET" && sync
			echo "restored MinUI's minarch from $STOCK"
		else
			echo "system minarch is an old Time Control copy and there is no backup"
			echo "of the original to restore; reinstall MinUI to get it back"
		fi
	fi

	# The Time Control build is made from one MinUI/NextUI release. If the
	# system minarch changed since it was first seen, the OS was updated:
	# leave it.
	if [ ! -f "$STOCK" ] && ! is_timecontrol "$TARGET"; then
		cp "$TARGET" "$STOCK"
	fi
	if [ -f "$STOCK" ] && ! is_timecontrol "$TARGET" && ! same "$STOCK" "$TARGET"; then
		echo "NOT ACTIVE: $TARGET changed since Time Control was installed;"
		echo "MinUI/NextUI was probably updated. Install the Time Control build"
		echo "for this release, then delete $STOCK."
		exit 0
	fi

	if mount -o bind "$PATCHED" "$TARGET" && same "$PATCHED" "$TARGET"; then
		echo "active: mounted $PATCHED"
	else
		echo "NOT ACTIVE: could not mount $PATCHED over $TARGET"
	fi
} >> "$LOG" 2>&1
