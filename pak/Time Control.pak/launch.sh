#!/bin/sh
# Time Control.pak: settings for the play-time limits

cd "$(dirname "$0")"

# First run (and every run after): make sure the limits are active.
./install.sh

if ! grep -q " $SYSTEM_PATH/bin/minarch.elf " /proc/mounts; then
	export TC_INACTIVE=1
fi

./timecontrol.elf > "$LOGS_PATH/timecontrol.txt" 2>&1
