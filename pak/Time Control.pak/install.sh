#!/bin/sh
# Adds Time Control to MinUI's auto.sh (run at every boot) and activates it
# now. Safe to run more than once.

PAK_DIR="$(cd "$(dirname "$0")" && pwd)"
AUTO_PATH="$USERDATA_PATH/auto.sh"
MARKER="# Time Control"

if ! grep -qF "$MARKER" "$AUTO_PATH" 2>/dev/null; then
	if [ ! -f "$AUTO_PATH" ]; then
		echo "#!/bin/sh" > "$AUTO_PATH"
	elif [ -n "$(tail -c 1 "$AUTO_PATH")" ]; then
		echo >> "$AUTO_PATH" # file did not end with a newline
	fi
	echo "\"$PAK_DIR/boot.sh\" $MARKER" >> "$AUTO_PATH"
	chmod +x "$AUTO_PATH"
	sync
fi

"$PAK_DIR/boot.sh"
