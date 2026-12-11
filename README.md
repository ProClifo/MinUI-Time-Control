# Time Control for MinUI

Play-time limits for [MinUI](https://github.com/shauninman/MinUI) on the
**TrimUI Smart** (MinUI platform `trimuismart`).

| Limit | Default | What it does |
|---|---|---|
| **Play time** | 20 min | How long you can play in one go. When it runs out, the game is saved and closed and a break starts. |
| **Break time** | 5 min | How long the break lasts. Games won't start until it is over. |
| **Daily time** | 100 min | Total play per day. When it is used up, games won't start until the next day. |

All three can be changed (or turned **Off**) in the **Time Control** tool.
The tool also has the saving options from
[Easier Saving](https://github.com/ProClifo/NextUI-Easier-Saving), such as
**Save & Quit** (see [Saving options](#saving-options)), so one pak does both.

When less than **5 minutes** of play are left (whichever limit ends first),
a countdown appears in the **top-right corner of the game**. It turns yellow
in the last minute.

## Installing

1. Use MinUI **v20251127-1** (the release this build is made from: see
   [Updating MinUI](#updating-minui)).
2. Unzip `TimeControl-trimuismart-minui-v20251127-1.zip` onto the root of
   the SD card. It adds `Tools/trimuismart/Time Control.pak`.
3. If you use the **Easier Saving** pak, delete
   `Tools/trimuismart/Easier Saving.pak`: Time Control includes it (see
   [Saving options](#saving-options)).
4. On the device, open **Tools → Time Control** once. That activates it,
   and from then on it is active after every boot.

The status line at the top of the tool shows today's play time
(`Today 35/100 min`) and any break still running. If it says
**Not active**, restart the device and open the tool again.

## Using the tool

| Button | Action |
|---|---|
| Up / Down | Choose a row |
| Left / Right | Change the value |
| A | Change the value (wraps to Off), toggle an option, or reset today |
| B | Back (changes are saved as you make them) |

- **Reset today**: clears today's play time and ends a running break.
- The rows below it are the [saving options](#saving-options). The status
  line explains the selected one.

## Saving options

These come from [Easier Saving](https://github.com/ProClifo/NextUI-Easier-Saving)
(built from a fixed commit, see `ES_REF` in `scripts/build.sh`) and work as
they do there:

| Option | What it does |
|---|---|
| Hide Save & Load | Removes Save and Load from the in-game menu |
| Save & Quit | Quit saves to the current slot first |
| Quicksave to Slot | The save made on sleep or power-off goes to the current slot |
| Always Resume | A resumes games that have a save |
| Reset in In-Game Menu | Adds Reset to the in-game menu |
| Low Battery Save | Saves at 10% and 5% battery |
| Save Interval | Saves to the current slot this often |

They are stored where Easier Saving keeps them
(`.userdata/shared/.easiersaving/settings.txt`), so settings made in Easier
Saving carry over. Changes apply from the next game (Always Resume: from the
next return to the MinUI menu).

The separate Easier Saving pak is no longer needed: delete
`Tools/trimuismart/Easier Saving.pak`. Its block in
`.userdata/trimuismart/auto.sh` (between `# >>> Easier Saving` and
`# <<< Easier Saving`) can be deleted too, but can also stay: Time Control
mounts its own files on top at every boot.

## What happens while playing

- Time counts only while a game is actually running: not in the in-game
  menu, not while the device sleeps, not in the MinUI menus.
- A pause at least as long as the break time counts as the break, so the
  next game starts a fresh session.
- When a limit is reached the game is saved the same way as MinUI's
  **Save & Quit** (in-game save data plus a save state in the current slot),
  a message explains why, and you return to MinUI. Press **X** on the game
  later to resume where it stopped.
- Starting a game during a break shows a countdown; when it reaches zero
  you can press A to play. When the daily time is used up the game will not
  start.

## Things to know

- **The TrimUI Smart has no battery-backed clock.** MinUI saves the time
  when the device turns off and restores it at boot, so the clock does not
  move while the device is off. The daily time therefore resets when the
  device's date changes, which may not happen overnight. To start the next
  day, use **Reset today** in the tool, or set the date with
  **Tools → Clock**. In simple mode, where Tools is hidden, delete
  `.userdata/trimuismart/timecontrol/state.txt` on a computer instead.
- For the same reason, breaks only count down while the device is on.
- Turn on **simple mode** (below) to stop Time Control being worked around
  on the device.
- Deleting the settings file brings back the defaults (20 / 5 / 100), not
  "unlimited".

## Locking it down with simple mode

MinUI's simple mode hides the whole Tools folder, so Files, Clock and
Time Control itself can't be opened on the device, and simple mode can only
be turned off from a computer. With simple mode on, nothing on the device
can change the limits, the clock or the saved play time.

1. Set the limits in **Tools → Time Control** and check that the status
   line shows today's play time (not **Not active**).
2. Turn the device off, put the SD card in a computer, and create an empty
   file named `enable-simple-mode` (no extension) in `.userdata/shared/`.

To change the limits later, either edit
`.userdata/trimuismart/timecontrol/config.txt` on a computer (minutes,
`0` = off), or delete `enable-simple-mode`, change them in the tool, and
create the file again. To start a new day, delete
`.userdata/trimuismart/timecontrol/state.txt` on a computer.

Even in simple mode:

- Anyone who can take the SD card out and edit it on a computer can change
  anything.
- Switching the device off mid-game loses at most the last 5 seconds of
  play time (it is saved every 5 seconds, in the background so the game
  never waits for the SD card).
- Leave the `Roms/Paks (PAK)` folder empty: anything put there runs like a
  tool, even in simple mode.

## How it works

Every MinUI game runs in `minarch`, MinUI's emulator frontend. Time Control
ships a build of minarch with [its changes](patches/apply-timecontrol.py)
that counts play time, draws the countdown and ends the game when a limit is
reached, plus Easier Saving's changes. It also ships a build of the MinUI
launcher (`minui.elf`) with Easier Saving's changes, for Always Resume.
At boot, MinUI runs `.userdata/trimuismart/auto.sh`; Time Control adds one
line there that bind-mounts both over the files in
`.system/trimuismart/bin/`. Nothing in `.system` is changed.
What it did is logged to `.userdata/trimuismart/logs/timecontrol-boot.txt`.

Files on the SD card:

| Path | Contents |
|---|---|
| `.userdata/trimuismart/timecontrol/config.txt` | The three limits (minutes, 0 = off) |
| `.userdata/trimuismart/timecontrol/state.txt` | Today's play time, current session, break end |
| `.userdata/trimuismart/timecontrol/*.elf.stock` | Copies of MinUI's minarch and launcher, to notice MinUI updates |
| `.userdata/shared/.easiersaving/settings.txt` | The saving options |
| `.userdata/trimuismart/auto.sh` | The boot line, marked `# Time Control` |

### Uninstalling

Delete the line ending in `# Time Control` from
`.userdata/trimuismart/auto.sh` (or the whole file if that was its only
line), delete `Tools/trimuismart/Time Control.pak` and the
`.userdata/trimuismart/timecontrol` folder, and restart.

### Updating MinUI

The patched minarch and launcher are built from one MinUI release. Time
Control keeps copies of MinUI's own; if the system files no longer match them
(MinUI was updated), Time Control leaves MinUI's in place, so the limits stop
working (the tool says **Not active**) rather than games breaking. Install
the Time Control build made for the new release, then delete the
`.elf.stock` files in `.userdata/trimuismart/timecontrol`. To build for a newer
release, run the build with `MINUI_TAG=<release tag>` (the changes may need
updating).

## Building

The device build uses MinUI's own Docker toolchain:

```bash
scripts/build.sh
```

The zip is written to `dist/`. The first run builds the toolchain image,
which compiles a full buildroot and takes a long time. Every push to GitHub
also builds the zip in GitHub Actions (see the run's **Artifacts**).

The time-tracking logic has desktop unit tests:

```bash
make test
```

### Layout

| Path | |
|---|---|
| `src/common/timecontrol.[ch]` | Play-time accounting shared by minarch and the tool |
| `src/tool/` | The Time Control settings tool (limits and saving options) |
| `patches/apply-timecontrol.py` | Applies the minarch changes to a MinUI checkout (after Easier Saving's patch) |
| `pak/Time Control.pak/` | Pak scripts (launch, install, boot) |
| `tests/` | Unit tests |
