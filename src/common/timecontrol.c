#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "timecontrol.h"

#define MAX_MINUTES (24 * 60)

static int clampMinutes(int m) {
	if (m < 0) return 0;
	if (m > MAX_MINUTES) return MAX_MINUTES;
	return m;
}

#ifndef TC_NEXTUI
static int fileExists(const char* root, const char* path) {
	char full[512];
	snprintf(full, sizeof(full), "%s%s", root, path);
	return access(full, F_OK) == 0;
}
#endif

int TC_hasClock(const char* platform, const char* userdata_path, const char* root) {
#ifdef TC_NEXTUI
	(void)platform; (void)userdata_path; (void)root;
	return 1;
#else
	if (!strcmp(platform, "miyoomini")) {
		char rtc[512];
		snprintf(rtc, sizeof(rtc), "%s/enable-rtc", userdata_path);
		return fileExists(root, "/customer/app/axp_test") // Plus only
			&& fileExists(root, rtc);
	}
	return 0;
#endif
}

void TC_effectiveConfig(const TC_Config* config, int has_clock, TC_Config* out) {
	*out = *config;
	if (!has_clock) out->daily_limit = 0;
}

static int day_time_zone = TC_LOCAL_TIME;

void TC_useTimeZone(int utc_offset) {
	day_time_zone = utc_offset;
}

int TC_localTimeZone(time_t now) {
	struct tm tm;
	localtime_r(&now, &tm);
	return (int)(tm.tm_gmtoff / 60);
}

void TC_dayKey(time_t now, char* out, int size) {
	struct tm tm;
	if (day_time_zone == TC_LOCAL_TIME) localtime_r(&now, &tm);
	else {
		time_t shifted = now + (time_t)day_time_zone * 60;
		gmtime_r(&shifted, &tm);
	}
	snprintf(out, size, "%04d-%02d-%02d", tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday);
}

void TC_formatTime(int seconds, char* out, int size) {
	if (seconds < 0) seconds = 0;
	int h = seconds / 3600;
	int m = (seconds / 60) % 60;
	int s = seconds % 60;
	if (h) snprintf(out, size, "%d:%02d:%02d", h, m, s);
	else snprintf(out, size, "%d:%02d", m, s);
}

void TC_defaultConfig(TC_Config* config) {
	config->play_limit = TC_DEFAULT_PLAY_LIMIT;
	config->rest_time = TC_DEFAULT_REST_TIME;
	config->daily_limit = TC_DEFAULT_DAILY_LIMIT;
	config->utc_offset = TC_LOCAL_TIME;
}

void TC_resetState(TC_State* state, time_t now) {
	memset(state, 0, sizeof(*state));
	TC_dayKey(now, state->day, sizeof(state->day));
}

static void joinPath(char* out, int size, const char* dir, const char* file) {
	snprintf(out, size, "%s/%s", dir, file);
}

// Write to a temp file and rename it over the old one, so a power cut while
// saving never leaves a half-written file behind.
static int writeFileAtomic(const char* path, const char* text) {
	char tmp[512];
	snprintf(tmp, sizeof(tmp), "%s.tmp", path);
	FILE* f = fopen(tmp, "w");
	if (!f) return 0;
	int ok = fputs(text, f) >= 0;
	ok = (fflush(f) == 0) && ok;
	fsync(fileno(f));
	ok = (fclose(f) == 0) && ok;
	if (!ok || rename(tmp, path) != 0) {
		unlink(tmp);
		return 0;
	}
	return 1;
}

// Reads "key=value" lines; calls fn for each.
typedef void (*TC_KeyValueFn)(const char* key, const char* value, void* ctx);
static int readKeyValues(const char* path, TC_KeyValueFn fn, void* ctx) {
	FILE* f = fopen(path, "r");
	if (!f) return 0;
	char line[256];
	while (fgets(line, sizeof(line), f)) {
		line[strcspn(line, "\r\n")] = '\0';
		char* eq = strchr(line, '=');
		if (!eq || line[0] == '#') continue;
		*eq = '\0';
		fn(line, eq + 1, ctx);
	}
	fclose(f);
	return 1;
}

static void configKey(const char* key, const char* value, void* ctx) {
	TC_Config* config = ctx;
	if (!strcmp(key, "play_limit")) config->play_limit = clampMinutes(atoi(value));
	else if (!strcmp(key, "rest_time")) config->rest_time = clampMinutes(atoi(value));
	else if (!strcmp(key, "daily_limit")) config->daily_limit = clampMinutes(atoi(value));
	else if (!strcmp(key, "utc_offset")) {
		int m = atoi(value);
		if (m >= -14 * 60 && m <= 14 * 60) config->utc_offset = m; // else: local time
	}
}

int TC_loadConfig(const char* dir, TC_Config* config) {
	char path[512];
	TC_defaultConfig(config);
	joinPath(path, sizeof(path), dir, TC_CONFIG_FILE);
	return readKeyValues(path, configKey, config);
}

int TC_saveConfig(const char* dir, const TC_Config* config) {
	char path[512];
	char text[512];
	joinPath(path, sizeof(path), dir, TC_CONFIG_FILE);
	int n = snprintf(text, sizeof(text),
		"# Time Control settings (minutes, 0 = no limit)\n"
		"play_limit=%d\nrest_time=%d\ndaily_limit=%d\n",
		config->play_limit, config->rest_time, config->daily_limit);
	if (config->utc_offset != TC_LOCAL_TIME) {
		snprintf(text + n, sizeof(text) - n,
			"# time zone days are counted in (minutes east of UTC), set by the tool\n"
			"utc_offset=%d\n", config->utc_offset);
	}
	return writeFileAtomic(path, text);
}

static void stateKey(const char* key, const char* value, void* ctx) {
	TC_State* state = ctx;
	if (!strcmp(key, "day")) {
		strncpy(state->day, value, sizeof(state->day) - 1);
		state->day[sizeof(state->day) - 1] = '\0';
	}
	else if (!strcmp(key, "day_played")) state->day_played = atoi(value);
	else if (!strcmp(key, "session_played")) state->session_played = atoi(value);
	else if (!strcmp(key, "last_play")) state->last_play = atol(value);
	else if (!strcmp(key, "rest_until")) state->rest_until = atol(value);
}

int TC_loadState(const char* dir, TC_State* state, time_t now) {
	char path[512];
	TC_resetState(state, now);
	joinPath(path, sizeof(path), dir, TC_STATE_FILE);
	int ok = readKeyValues(path, stateKey, state);
	if (state->day_played < 0) state->day_played = 0;
	if (state->session_played < 0) state->session_played = 0;
	return ok;
}

int TC_saveState(const char* dir, const TC_State* state) {
	char path[512];
	char text[256];
	joinPath(path, sizeof(path), dir, TC_STATE_FILE);
	snprintf(text, sizeof(text),
		"day=%s\nday_played=%d\nsession_played=%d\nlast_play=%ld\nrest_until=%ld\n",
		state->day, state->day_played, state->session_played,
		state->last_play, state->rest_until);
	return writeFileAtomic(path, text);
}

void TC_startNewDay(TC_State* state, time_t now) {
	TC_dayKey(now, state->day, sizeof(state->day));
	state->day_played = 0;
	state->session_played = 0;
	state->last_play = 0;
	state->rest_until = 0;
}

void TC_update(TC_State* state, const TC_Config* config, time_t now) {
	char today[16];
	TC_dayKey(now, today, sizeof(today));
	if (strcmp(today, state->day) > 0) {
		// New day: the daily allowance starts over. A break in progress
		// still has to be finished. Only a date later than the stored one
		// counts: the TrimUI Smart restores its clock at boot from a time
		// saved earlier, so after a hard power-off just past midnight the
		// date can go back a day, and that must not give a fresh allowance.
		strcpy(state->day, today);
		state->day_played = 0;
	}

	long rest = config->rest_time * 60L;

	// If the clock was moved backwards, don't let that stretch the break or
	// the rest gap beyond what the settings allow.
	if (state->last_play > now) state->last_play = now;
	if (state->rest_until > now + rest) state->rest_until = rest ? now + rest : 0;

	if (state->rest_until && now >= state->rest_until) {
		state->rest_until = 0;
		state->session_played = 0;
	}

	// A player who stopped on their own for at least the rest time has had
	// their break, so the next game starts a fresh session. (With no rest
	// time set, a one-minute pause counts.)
	long gap = rest ? rest : 60;
	if (state->session_played > 0 && now - state->last_play >= gap) {
		state->session_played = 0;
	}
}

int TC_check(const TC_State* state, const TC_Config* config, time_t now, int* seconds) {
	if (config->daily_limit && state->day_played >= config->daily_limit * 60) {
		*seconds = 0;
		return TC_BLOCK_DAILY;
	}
	if (state->rest_until > now) {
		*seconds = (int)(state->rest_until - now);
		return TC_BLOCK_REST;
	}

	int left = -1;
	if (config->play_limit) {
		left = config->play_limit * 60 - state->session_played;
	}
	if (config->daily_limit) {
		int day_left = config->daily_limit * 60 - state->day_played;
		if (left < 0 || day_left < left) left = day_left;
	}
	*seconds = left;
	return TC_OK;
}

int TC_addPlay(TC_State* state, const TC_Config* config, int seconds, time_t now) {
	if (seconds <= 0) seconds = 0;
	state->day_played += seconds;
	state->session_played += seconds;
	state->last_play = now;

	if (config->daily_limit && state->day_played >= config->daily_limit * 60) {
		return TC_BLOCK_DAILY;
	}
	if (config->play_limit && state->session_played >= config->play_limit * 60) {
		// The session is over. With a rest time set, a break starts now;
		// with none, the game still ends but a new one may start at once.
		state->session_played = 0;
		if (config->rest_time) state->rest_until = now + config->rest_time * 60L;
		return TC_BLOCK_REST;
	}
	return TC_OK;
}
