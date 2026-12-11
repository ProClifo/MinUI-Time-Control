#!/bin/sh
# Run at boot from MinUI's auto.sh (and by install.sh). Puts the Time
# Control build of minarch (the emulator frontend every game runs in) in
# place of the stock one.
#
# The stock file is copied to .userdata/trimuismart/timecontrol/ first, so
# it can be restored (see the README). A bind mount would avoid touching
# .system, but the TrimUI Smart's exFAT driver accepts a file bind mount
# without redirecting the file, so the file is copied instead.
#
# What it does is logged to .userdata/trimuismart/logs/timecontrol-boot.txt

PAK_DIR="$(cd "$(dirname "$0")" && pwd)"
TARGET="$SYSTEM_PATH/bin/minarch.elf"
PATCHED="$PAK_DIR/minarch.elf"
TC_DIR="$USERDATA_PATH/timecontrol"
STOCK="$TC_DIR/minarch.elf.stock"
LOG="${LOGS_PATH:-/tmp}/timecontrol-boot.txt"

same() {
	if command -v cmp > /dev/null 2>&1; then
		cmp -s "$1" "$2"
	else
		[ "$(md5sum < "$1")" = "$(md5sum < "$2")" ]
	fi
}

{
	echo "--- $(date) boot.sh"

	if [ ! -f "$PATCHED" ] || [ ! -f "$TARGET" ]; then
		echo "missing $PATCHED or $TARGET"
		exit 0
	fi

	# Undo the bind mount earlier versions used.
	tries=0
	while grep -q " $TARGET " /proc/mounts && [ $tries -lt 5 ]; do
		umount "$TARGET" && echo "removed old bind mount"
		tries=$((tries + 1))
	done

	if same "$PATCHED" "$TARGET"; then
		echo "active"
		exit 0
	fi

	mkdir -p "$TC_DIR"
	# An earlier Time Control build is replaced like the stock file.
	is_timecontrol=0
	grep -q "Time for a break" "$TARGET" && is_timecontrol=1
	if [ $is_timecontrol = 0 ] && [ -f "$STOCK" ] && ! same "$STOCK" "$TARGET"; then
		# minarch changed since the backup was made: MinUI was updated. The
		# Time Control build is made from one MinUI release and may not
		# work with another, so leave MinUI's own minarch in place.
		echo "NOT ACTIVE: $TARGET is neither the Time Control build nor the"
		echo "stock file it replaced; MinUI was probably updated. Install the"
		echo "Time Control build for this MinUI release, or delete $STOCK"
		echo "to use this one anyway."
		exit 0
	fi

	[ -f "$STOCK" ] || [ $is_timecontrol = 1 ] || cp "$TARGET" "$STOCK"
	cp "$PATCHED" "$TARGET.tmp" && mv -f "$TARGET.tmp" "$TARGET"
	sync

	if same "$PATCHED" "$TARGET"; then
		echo "active: copied the Time Control build to $TARGET"
	else
		echo "NOT ACTIVE: could not copy to $TARGET"
		rm -f "$TARGET.tmp"
	fi
	ls -l "$PATCHED" "$TARGET" "$STOCK"
} >> "$LOG" 2>&1
