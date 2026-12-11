#!/bin/sh
# Time Control.pak: settings for the play-time limits

cd "$(dirname "$0")"

# First run (and every run after): make sure the limits are active.
./install.sh

# Active only if the system minarch and minui really are this pak's builds.
same() {
	if command -v cmp > /dev/null 2>&1; then
		cmp -s "$1" "$2"
	else
		[ "$(md5sum < "$1")" = "$(md5sum < "$2")" ]
	fi
}
for bin in minarch.elf minui.elf; do
	same "./$bin" "$SYSTEM_PATH/bin/$bin" || export TC_INACTIVE=1
done

./timecontrol.elf > "$LOGS_PATH/timecontrol.txt" 2>&1
