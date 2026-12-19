# Time Control for MinUI and NextUI

Play-time limits for handhelds running [MinUI](https://github.com/shauninman/MinUI)
or [NextUI](https://github.com/LoveRetro/NextUI):

| Device | OS | Download |
|---|---|---|
| TrimUI Smart | MinUI v20251127-1 | `Time Control (MinUI).zip` |
| Miyoo Mini / Mini Plus | MinUI v20251127-1 | `Time Control (MinUI).zip` |
| TrimUI Brick / Smart Pro | NextUI v6.15.0 | `Time Control (NextUI).zip` |

| Limit | Default | What it does |
|---|---|---|
| **Play time** | 20 min | How long you can play in one go. When it runs out, the game is saved and closed and a break starts. |
| **Break time** | 2 min | How long the break lasts. Games won't start until it is over. |
| **Daily time** | 100 min | Total play per day. When it is used up, games won't start until the next day. Only on devices with a clock, see below. |

All of them can be changed (or turned **Off**) in the **Time Control** tool.

When less than **5 minutes** of play are left (whichever limit ends first),
a countdown appears in the **top-right corner of the game**. It turns yellow
in the last minute.

## Daily time needs a clock

The daily time only works on a device whose clock keeps running while it is
off, so the date changes overnight:

| Device | Daily time |
|---|---|
| TrimUI Brick / Smart Pro (NextUI) | Yes |
| Miyoo Mini Plus (MinUI) | Yes, after turning on its clock: create an empty file named `enable-rtc` (no extension) in `.userdata/miyoomini/` on the SD card, then set the time in **Tools → Clock** |
| Miyoo Mini without Plus (MinUI) | No |
| TrimUI Smart (MinUI) | No |

On the others MinUI sets the clock back, at every start, to the time the
device was turned off, so the date doesn't change overnight. There the tool
hides **Daily time**, only play time and breaks apply, and **Reset today**
becomes **End break**. Breaks also only count down while the device is on.

## Installing

1. Use the OS release the build is made from (the table above; see
   [Updating MinUI or NextUI](#updating-minui-or-nextui)).
2. Unzip the zip for your OS onto the root of the SD card. It adds
   `Tools/<platform>/Time Control.pak`.
3. On the device, open **Tools → Time Control** once. That activates it,
   and from then on it is active after every start.

The status line at the top of the tool shows today's play time
(`Today 35/100 min`, or `No clock, no daily time`) and any break still
running. If it says **Not active**, restart the device and open the tool
again.

## Using the tool

| Button | Action |
|---|---|
| Up / Down | Choose a row |
| Left / Right | Change the value |
| A | Change the value (wraps to Off), or reset today / end the break |
| B | Back (changes are saved as you make them) |

- **Reset today**: clears today's play time and ends a running break.
  (**End break** on devices without a clock.)

## What happens while playing

- Time counts only while a game is actually running: not in the in-game
  menu, not while the device sleeps, not in the MinUI/NextUI menus.
- A pause at least as long as the break time counts as the break, so the
  next game starts a fresh session.
- When a limit is reached the game is saved the same way as **Save & Quit**
  (in-game save data plus a save state in the current slot), a message
  explains why, and you return to the menu. Press **X** on the game later
  to resume where it stopped.
- Starting a game during a break shows a countdown; when it reaches zero
  you can press A to play. When the daily time is used up the game will not
  start.

## Locking it down with simple mode

MinUI's and NextUI's simple mode hides the whole Tools folder, so Files,
Clock and Time Control itself can't be opened on the device, and simple mode
can only be turned off from a computer.

1. Set the limits in **Tools → Time Control** and check that the status
   line shows today's play time (not **Not active**).
2. Turn the device off, put the SD card in a computer, and create an empty
   file named `enable-simple-mode` (no extension) in `.userdata/shared/`.

To change the limits later, either edit
`.userdata/<platform>/timecontrol/config.txt` on a computer (minutes,
`0` = off), or delete `enable-simple-mode`, change them in the tool, and
create the file again. To start a new day early, delete
`.userdata/<platform>/timecontrol/state.txt` on a computer.

Even in simple mode:

- Anyone who can take the SD card out and edit it on a computer can change
  anything.
- Switching the device off mid-game loses at most the last 5 seconds of
  play time (it is saved every 5 seconds, in the background so the game
  never waits for the SD card).
- On NextUI, **Settings** stays open from the quick menu. Changing the time
  zone there doesn't affect the daily time: days are counted in the time
  zone the device had when the Time Control tool was last opened (stored in
  `config.txt` as `utc_offset`, minutes east of UTC). After a daylight
  saving change, the day turns over an hour early or late until the tool is
  opened again.
- On MinUI, leave the `Roms/Paks (PAK)` folder empty: anything put there
  runs like a tool, even in simple mode.

## How it works

Every game runs in `minarch`, the emulator frontend. Time Control ships a
build of minarch with [its changes](src/minarch/tc_minarch.c) (added by
[`patches/apply-timecontrol.py`](patches/apply-timecontrol.py)) that count
play time, draw the countdown and end the game when a limit is reached. It
is bind-mounted over `.system/<platform>/bin/minarch.elf` at every start;
nothing in `.system` is changed:

- **MinUI** runs `.userdata/<platform>/auto.sh` at boot; Time Control adds
  one line there, marked `# Time Control`.
- **NextUI** runs hooks: Time Control adds
  `.userdata/tg5040/.hooks/boot.d/timecontrol.sync.sh` (at boot) and
  `.hooks/pre-launch.d/timecontrol.sync.sh` (before each game, puts Time
  Control's minarch back if something replaced it).

What it did is logged to `.userdata/<platform>/logs/timecontrol-boot.txt`.

Files on the SD card:

| Path | Contents |
|---|---|
| `.userdata/<platform>/timecontrol/config.txt` | The three limits (minutes, 0 = off) and the time zone days are counted in |
| `.userdata/<platform>/timecontrol/state.txt` | Today's play time, current session, break end |
| `.userdata/<platform>/timecontrol/minarch.elf.stock` | A copy of the OS's minarch, to notice updates |

### With Easier Saving

[Easier Saving](https://github.com/ProClifo/NextUI-Easier-Saving) replaces
minarch too, and only one minarch can be in place. So Time Control's minarch
also includes Easier Saving's minarch changes (built from a fixed Easier
Saving commit, see `ES_REF` in `scripts/build.sh`). They follow Easier
Saving's settings, so Save & Quit and its other in-game options keep
working; without Easier Saving installed they are off. At boot Easier
Saving mounts its minarch first, then Time Control mounts its own on top.
Easier Saving's launcher (for Always Resume) is left alone.

- **MinUI: after changing Easier Saving's settings, restart the device** (or
  open Time Control once). Closing the Easier Saving tool puts its own
  minarch back, which turns the limits off until then. On NextUI the
  pre-launch hook takes care of this.
- After updating Easier Saving, its newest in-game changes only reach Time
  Control's minarch once Time Control is rebuilt with the new `ES_REF`.

### Uninstalling

- MinUI: delete the line ending in `# Time Control` from
  `.userdata/<platform>/auto.sh` (or the whole file if that was its only
  line).
- NextUI: delete the two `timecontrol.sync.sh` files in
  `.userdata/tg5040/.hooks/boot.d/` and `.hooks/pre-launch.d/`.

Then delete `Tools/<platform>/Time Control.pak` and the
`.userdata/<platform>/timecontrol` folder, and restart.

### Updating MinUI or NextUI

The patched minarch is built from one OS release. Time Control keeps a copy
of the OS's minarch; if the system minarch no longer matches it (the OS was
updated), Time Control leaves the OS's in place, so the limits stop working
(the tool says **Not active**) rather than games breaking. Install the Time
Control build made for the new release, then delete
`.userdata/<platform>/timecontrol/minarch.elf.stock`. To build for a newer
release, run the build with `MINUI_TAG=<release tag>` or
`NEXTUI_TAG=<release tag>` (the changes may need updating).

## Building

The device builds use each OS's own Docker toolchain:

```bash
scripts/build.sh
```

That builds every device; pass targets to build only some:
`minui-trimuismart`, `minui-miyoomini`, `nextui-tg5040` (NextUI's toolchain
image is arm64). The zips are written to `dist/`. The TrimUI Smart
toolchain image compiles a full buildroot the first time, which takes a
long time. Every push to GitHub also builds the zips in GitHub Actions (see
the run's **Artifacts**).

The time-tracking logic has desktop unit tests:

```bash
make test
```

### Layout

| Path | |
|---|---|
| `src/common/timecontrol.[ch]` | Play-time accounting shared by minarch and the tool |
| `src/minarch/tc_minarch.c` | Time Control's part of minarch |
| `src/tool/` | The Time Control settings tool (`makefile.minui`, `makefile.nextui`) |
| `patches/apply-timecontrol.py` | Adds Time Control to a MinUI or NextUI checkout's minarch |
| `pak/Time Control.pak/` | Pak scripts (launch, install, boot) |
| `scripts/` | Build and packaging |
| `tests/` | Unit tests |
