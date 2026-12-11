// Time Control for MinUI: shared play-time accounting.
//
// Used by the patched minarch (counts play time, shows the countdown, ends
// the game when a limit is reached) and by the Time Control tool (settings).
// Plain C, no SDL, so it can be unit tested on a desktop.

#ifndef TIMECONTROL_H
#define TIMECONTROL_H

#include <time.h>

// Defaults requested for the first release (minutes, 0 = no limit).
#define TC_DEFAULT_PLAY_LIMIT   20 // consecutive play
#define TC_DEFAULT_REST_TIME     5 // break after a full session
#define TC_DEFAULT_DAILY_LIMIT 100 // total per day

// The countdown appears in the corner of the game when fewer than this many
// seconds of play are left (session or daily, whichever ends first).
#define TC_WARN_SECONDS (5 * 60)

#define TC_PIN_LENGTH 4

#define TC_CONFIG_FILE "config.txt"
#define TC_STATE_FILE  "state.txt"

typedef struct {
	int play_limit;  // minutes of consecutive play, 0 = off
	int rest_time;   // minutes of rest after a full session, 0 = off
	int daily_limit; // minutes per day, 0 = off
	char pin[TC_PIN_LENGTH + 1]; // parent code (button letters), "" = none
} TC_Config;

typedef struct {
	char day[16];       // YYYY-MM-DD the counters below belong to
	int day_played;     // seconds played on `day`
	int session_played; // seconds played in the current session
	long last_play;     // wall clock of the last counted second
	long rest_until;    // wall clock when the current break ends, 0 = none
	long code_locked_until; // wall clock until which the parent code can't be tried
} TC_State;

enum {
	TC_OK = 0,
	TC_BLOCK_REST,  // in a break after a full session
	TC_BLOCK_DAILY, // daily allowance used up
};

void TC_defaultConfig(TC_Config* config);
void TC_resetState(TC_State* state, time_t now);

// Return 1 if the file was read. A missing or damaged file gives the
// defaults (config) or a fresh day (state), never "unlimited".
int TC_loadConfig(const char* dir, TC_Config* config);
int TC_saveConfig(const char* dir, const TC_Config* config);
int TC_loadState(const char* dir, TC_State* state, time_t now);
int TC_saveState(const char* dir, const TC_State* state);

// Roll over to a new day, end a finished break, and end a session the
// player has already rested from. Call before TC_check.
void TC_update(TC_State* state, const TC_Config* config, time_t now);

// Returns TC_OK or TC_BLOCK_*. *seconds receives:
//   TC_OK          seconds of play left (-1 if no limit applies)
//   TC_BLOCK_REST  seconds of break left
//   TC_BLOCK_DAILY 0
int TC_check(const TC_State* state, const TC_Config* config, time_t now, int* seconds);

// Count `seconds` of play. Returns TC_OK, or the TC_BLOCK_* reason if a
// limit was reached (a reached session limit starts the break).
int TC_addPlay(TC_State* state, const TC_Config* config, int seconds, time_t now);

// Parent override: today's play time starts over and any break ends.
// (The TrimUI Smart's clock stops while it is off, so the date may not
// change overnight; this is how a parent starts the next day.)
void TC_startNewDay(TC_State* state, time_t now);

// "YYYY-MM-DD" for `now` in local time.
void TC_dayKey(time_t now, char* out, int size);

// "M:SS" (or "H:MM:SS")
void TC_formatTime(int seconds, char* out, int size);

#endif
