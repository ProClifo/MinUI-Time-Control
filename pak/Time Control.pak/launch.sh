#!/bin/sh
# Time Control.pak: settings for the play-time limits

cd "$(dirname "$0")"

# First run (and every run after): make sure the limits are active.
./install.sh

# Active only if the system minarch really is the Time Control build.
if command -v cmp > /dev/null 2>&1; then
	cmp -s ./minarch.elf "$SYSTEM_PATH/bin/minarch.elf" || export TC_INACTIVE=1
elif [ "$(md5sum < ./minarch.elf)" != "$(md5sum < "$SYSTEM_PATH/bin/minarch.elf")" ]; then
	export TC_INACTIVE=1
fi

./timecontrol.elf > "$LOGS_PATH/timecontrol.txt" 2>&1
