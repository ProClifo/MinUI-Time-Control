#!/bin/sh
# Run at boot from MinUI's auto.sh (and by install.sh when the tool opens).
# Bind-mounts the pak's builds of minarch (the emulator frontend every game
# runs in) and minui (the launcher) over the system ones. Nothing in .system
# is changed. minarch has Time Control's and Easier Saving's changes, minui
# has Easier Saving's (Always Resume).
#
# What it does is logged to .userdata/trimuismart/logs/timecontrol-boot.txt

PAK_DIR="$(cd "$(dirname "$0")" && pwd)"
BINARIES="minarch.elf minui.elf"
TC_DIR="$USERDATA_PATH/timecontrol" # holds <binary>.stock: MinUI's own, to notice MinUI updates
LOG="${LOGS_PATH:-/tmp}/timecontrol-boot.txt"

same() {
	if command -v cmp > /dev/null 2>&1; then
		cmp -s "$1" "$2"
	else
		[ "$(md5sum < "$1")" = "$(md5sum < "$2")" ]
	fi
}

is_mounted() {
	grep -q " $1 " /proc/mounts
}

is_timecontrol() {
	grep -q "Time for a break" "$1"
}

{
	echo "--- $(date) boot.sh"
	mkdir -p "$TC_DIR"

	active=1
	for bin in $BINARIES; do
		target="$SYSTEM_PATH/bin/$bin"
		if [ ! -f "$PAK_DIR/$bin" ] || [ ! -f "$target" ]; then
			echo "missing $PAK_DIR/$bin or $target"
			exit 0
		fi
		same "$PAK_DIR/$bin" "$target" || active=0
	done
	if [ $active = 1 ]; then
		echo "active (already mounted)"
		exit 0
	fi

	compatible=1
	for bin in $BINARIES; do
		target="$SYSTEM_PATH/bin/$bin"
		stock="$TC_DIR/$bin.stock"

		# Look at the file underneath: take off any earlier mount, Time
		# Control's or the separate Easier Saving pak's.
		tries=0
		while is_mounted "$target" && [ $tries -lt 10 ]; do
			umount "$target" || break
			tries=$((tries + 1))
		done
		[ $tries -gt 0 ] && echo "unmounted $bin ($tries)"

		# An earlier Time Control version copied its minarch over the
		# system one. Put MinUI's original back.
		if [ "$bin" = "minarch.elf" ] && is_timecontrol "$target"; then
			if [ -f "$stock" ] && ! is_timecontrol "$stock"; then
				cp "$stock" "$target.tmp" && mv -f "$target.tmp" "$target" && sync
				echo "restored MinUI's minarch from $stock"
			else
				echo "system minarch is an old Time Control copy with no backup of"
				echo "MinUI's; reinstall MinUI to get it back"
			fi
		fi

		# The pak's builds are made from one MinUI release. If a system file
		# changed since it was first seen, MinUI was updated.
		if [ ! -f "$stock" ] && ! is_timecontrol "$target"; then
			cp "$target" "$stock"
		fi
		if [ -f "$stock" ] && ! same "$stock" "$target"; then
			echo "$target changed since Time Control was installed"
			compatible=0
		fi
	done

	if [ $compatible = 0 ]; then
		echo "NOT ACTIVE: MinUI was probably updated. Install the Time Control"
		echo "build for this MinUI release, then delete $TC_DIR/*.stock."
		exit 0
	fi

	for bin in $BINARIES; do
		target="$SYSTEM_PATH/bin/$bin"
		if mount -o bind "$PAK_DIR/$bin" "$target" && same "$PAK_DIR/$bin" "$target"; then
			echo "mounted $bin"
		else
			echo "NOT ACTIVE: could not mount $PAK_DIR/$bin over $target"
		fi
	done
} >> "$LOG" 2>&1
