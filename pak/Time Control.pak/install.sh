#!/bin/sh
# Makes Time Control run at every boot, then activates it now. Safe to run
# more than once.
#   MinUI:  a line in .userdata/<platform>/auto.sh
#   NextUI: boot and pre-launch hooks in .userdata/<platform>/.hooks. The
#           pre-launch hook puts Time Control's minarch back before each game
#           if something else (eg. the Easier Saving tool) replaced it.

PAK_DIR="$(cd "$(dirname "$0")" && pwd)"
OS="$(cat "$PAK_DIR/os.txt" 2>/dev/null)"

if [ "$OS" = "nextui" ]; then
	HOOKS="$USERDATA_PATH/.hooks"
	for dir in boot.d pre-launch.d; do
		# .sync.sh: runs before NextUI goes on (after Easier Saving's, by name)
		hook="$HOOKS/$dir/timecontrol.sync.sh"
		line="\"$PAK_DIR/boot.sh\""
		if ! grep -qF "$line" "$hook" 2>/dev/null; then
			mkdir -p "$HOOKS/$dir"
			{
				echo "#!/bin/sh"
				echo "# Time Control: delete Tools/$PLATFORM/Time Control.pak and this file to uninstall"
				echo "[ -f $line ] && $line"
			} > "$hook"
			chmod +x "$hook"
			sync
		fi
	done
else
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
fi

"$PAK_DIR/boot.sh"
