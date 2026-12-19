#define _GNU_SOURCE // timegm
// Host-side tests for src/common/timecontrol.c
// Run with: make test

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "timecontrol.h"

static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); failures++; } } while (0)

// A fixed noon so adding a few hours never crosses midnight by accident.
static time_t noon(int day_offset) {
	struct tm tm = {0};
	tm.tm_year = 2026 - 1900; tm.tm_mon = 11; tm.tm_mday = 11 + day_offset;
	tm.tm_hour = 12; tm.tm_isdst = -1;
	return mktime(&tm);
}

// Plays second by second, like minarch does; returns seconds played until a
// limit stopped play (or `max`).
static int play(TC_State* s, const TC_Config* c, time_t* now, int max, int* reason) {
	*reason = TC_OK;
	for (int i = 1; i <= max; i++) {
		*now += 1;
		int r = TC_addPlay(s, c, 1, *now);
		if (r != TC_OK) { *reason = r; return i; }
	}
	return max;
}

static void test_defaults(void) {
	TC_Config c;
	TC_defaultConfig(&c);
	CHECK(c.play_limit == 20);
	CHECK(c.rest_time == 2);
	CHECK(c.daily_limit == 100);
}

static void test_session_then_rest(void) {
	TC_Config c; TC_defaultConfig(&c);
	c.rest_time = 5;
	time_t now = noon(0);
	TC_State s; TC_resetState(&s, now);
	int left, reason;

	TC_update(&s, &c, now);
	CHECK(TC_check(&s, &c, now, &left) == TC_OK);
	CHECK(left == 20 * 60);

	CHECK(play(&s, &c, &now, 3600, &reason) == 20 * 60);
	CHECK(reason == TC_BLOCK_REST);

	TC_update(&s, &c, now);
	CHECK(TC_check(&s, &c, now, &left) == TC_BLOCK_REST);
	CHECK(left == 5 * 60);

	now += 4 * 60;
	TC_update(&s, &c, now);
	CHECK(TC_check(&s, &c, now, &left) == TC_BLOCK_REST);
	CHECK(left == 60);

	now += 60;
	TC_update(&s, &c, now);
	CHECK(TC_check(&s, &c, now, &left) == TC_OK);
	CHECK(left == 20 * 60); // fresh session, 80 min left today
}

static void test_daily_limit(void) {
	TC_Config c; TC_defaultConfig(&c);
	time_t now = noon(0);
	TC_State s; TC_resetState(&s, now);
	int left, reason, total = 0;

	for (int session = 0; session < 5; session++) { // 5 x 20 min = 100 min
		TC_update(&s, &c, now);
		CHECK(TC_check(&s, &c, now, &left) == TC_OK);
		total += play(&s, &c, &now, 3600, &reason);
		now += 5 * 60;
	}
	CHECK(total == 100 * 60);
	CHECK(reason == TC_BLOCK_DAILY);

	TC_update(&s, &c, now);
	CHECK(TC_check(&s, &c, now, &left) == TC_BLOCK_DAILY);

	// still blocked later the same day
	now += 3 * 3600;
	TC_update(&s, &c, now);
	CHECK(TC_check(&s, &c, now, &left) == TC_BLOCK_DAILY);

	// next day starts over
	now = noon(1);
	TC_update(&s, &c, now);
	CHECK(TC_check(&s, &c, now, &left) == TC_OK);
	CHECK(left == 20 * 60);
	CHECK(s.day_played == 0);
}

static void test_daily_shorter_than_session(void) {
	TC_Config c; TC_defaultConfig(&c);
	time_t now = noon(0);
	TC_State s; TC_resetState(&s, now);
	s.day_played = 90 * 60; // 10 min left today
	int left;
	TC_update(&s, &c, now);
	CHECK(TC_check(&s, &c, now, &left) == TC_OK);
	CHECK(left == 10 * 60);
}

static void test_voluntary_break_resets_session(void) {
	TC_Config c; TC_defaultConfig(&c);
	time_t now = noon(0);
	TC_State s; TC_resetState(&s, now);
	int left, reason;

	play(&s, &c, &now, 15 * 60, &reason);
	CHECK(reason == TC_OK);

	// a short pause does not reset the session
	now += 60;
	TC_update(&s, &c, now);
	TC_check(&s, &c, now, &left);
	CHECK(left == 5 * 60);

	// a pause as long as the rest time does
	now += 4 * 60;
	TC_update(&s, &c, now);
	TC_check(&s, &c, now, &left);
	CHECK(left == 20 * 60);
	CHECK(s.day_played == 15 * 60);
}

static void test_no_limits(void) {
	TC_Config c = { 0, 0, 0, TC_LOCAL_TIME };
	time_t now = noon(0);
	TC_State s; TC_resetState(&s, now);
	int left, reason;
	CHECK(play(&s, &c, &now, 5 * 3600, &reason) == 5 * 3600);
	CHECK(reason == TC_OK);
	TC_update(&s, &c, now);
	CHECK(TC_check(&s, &c, now, &left) == TC_OK);
	CHECK(left == -1);
}

static void test_session_limit_without_rest(void) {
	TC_Config c = { 20, 0, 0, TC_LOCAL_TIME };
	time_t now = noon(0);
	TC_State s; TC_resetState(&s, now);
	int left, reason;
	CHECK(play(&s, &c, &now, 3600, &reason) == 20 * 60);
	CHECK(reason == TC_BLOCK_REST);
	TC_update(&s, &c, now);
	CHECK(TC_check(&s, &c, now, &left) == TC_OK);
	CHECK(left == 20 * 60);
}

static void test_clock_moved_back(void) {
	TC_Config c; TC_defaultConfig(&c);
	time_t now = noon(0);
	TC_State s; TC_resetState(&s, now);
	int left, reason;
	play(&s, &c, &now, 3600, &reason);
	CHECK(reason == TC_BLOCK_REST);
	now -= 2 * 3600; // clock set back two hours, same day
	TC_update(&s, &c, now);
	CHECK(TC_check(&s, &c, now, &left) == TC_BLOCK_REST);
	CHECK(left <= 5 * 60);
}

static void test_date_moved_back_keeps_daily(void) {
	TC_Config c; TC_defaultConfig(&c);
	time_t now = noon(1);
	TC_State s; TC_resetState(&s, now);
	s.day_played = 100 * 60; // used up today
	int left;

	// clock restored to the previous day after a hard power-off
	now = noon(0);
	TC_update(&s, &c, now);
	CHECK(TC_check(&s, &c, now, &left) == TC_BLOCK_DAILY);

	// ...and crossing that midnight again doesn't give a second allowance
	now = noon(1);
	TC_update(&s, &c, now);
	CHECK(TC_check(&s, &c, now, &left) == TC_BLOCK_DAILY);

	// the real next day does
	now = noon(2);
	TC_update(&s, &c, now);
	CHECK(TC_check(&s, &c, now, &left) == TC_OK);
}

static void test_start_new_day(void) {
	TC_Config c; TC_defaultConfig(&c);
	time_t now = noon(0);
	TC_State s; TC_resetState(&s, now);
	int left, reason;
	s.day_played = 90 * 60;
	play(&s, &c, &now, 3600, &reason); // uses up the day
	CHECK(reason == TC_BLOCK_DAILY);

	TC_startNewDay(&s, now);
	TC_update(&s, &c, now);
	CHECK(TC_check(&s, &c, now, &left) == TC_OK);
	CHECK(left == 20 * 60);

	// also ends a break
	play(&s, &c, &now, 3600, &reason);
	CHECK(reason == TC_BLOCK_REST);
	TC_startNewDay(&s, now);
	TC_update(&s, &c, now);
	CHECK(TC_check(&s, &c, now, &left) == TC_OK);
}

static void test_files(void) {
	char dir[] = "/tmp/tc_test_XXXXXX";
	CHECK(mkdtemp(dir) != NULL);
	time_t now = noon(0);

	TC_Config c;
	CHECK(TC_loadConfig(dir, &c) == 0); // missing file = defaults
	CHECK(c.play_limit == 20 && c.rest_time == 2 && c.daily_limit == 100);

	c.play_limit = 30; c.rest_time = 10; c.daily_limit = 90;
	CHECK(TC_saveConfig(dir, &c));
	TC_Config d;
	CHECK(TC_loadConfig(dir, &d) == 1);
	CHECK(d.play_limit == 30 && d.rest_time == 10 && d.daily_limit == 90);

	TC_State s; TC_resetState(&s, now);
	s.day_played = 123; s.session_played = 45; s.last_play = now; s.rest_until = now + 300;
	CHECK(TC_saveState(dir, &s));
	TC_State t;
	CHECK(TC_loadState(dir, &t, now) == 1);
	CHECK(!strcmp(t.day, s.day));
	CHECK(t.day_played == 123 && t.session_played == 45);
	CHECK(t.last_play == now && t.rest_until == now + 300);

	// damaged values fall back to safe ones
	char path[256];
	snprintf(path, sizeof(path), "%s/%s", dir, TC_CONFIG_FILE);
	FILE* f = fopen(path, "w");
	fputs("play_limit=-5\ndaily_limit=99999\n", f);
	fclose(f);
	CHECK(TC_loadConfig(dir, &d) == 1);
	CHECK(d.play_limit == 0);
	CHECK(d.daily_limit == 24 * 60);
	CHECK(d.rest_time == 2);

	snprintf(path, sizeof(path), "rm -rf %s", dir);
	CHECK(system(path) == 0);
}

static void test_format(void) {
	char buf[16];
	TC_formatTime(299, buf, sizeof(buf)); CHECK(!strcmp(buf, "4:59"));
	TC_formatTime(5, buf, sizeof(buf)); CHECK(!strcmp(buf, "0:05"));
	TC_formatTime(3725, buf, sizeof(buf)); CHECK(!strcmp(buf, "1:02:05"));
	TC_formatTime(-3, buf, sizeof(buf)); CHECK(!strcmp(buf, "0:00"));
}

static void test_has_clock(void) {
	char root[] = "/tmp/tc_clock_XXXXXX";
	CHECK(mkdtemp(root) != NULL);
	char path[512];
	const char* ud = "/mnt/SDCARD/.userdata/miyoomini";

	// MinUI resets the clock at boot
	CHECK(!TC_hasClock("trimuismart", "/mnt/SDCARD/.userdata/trimuismart", root));
	CHECK(!TC_hasClock("miyoomini", ud, root));

	// Miyoo Mini Plus with enable-rtc
	snprintf(path, sizeof(path), "mkdir -p %s/customer/app %s%s && touch %s/customer/app/axp_test", root, root, ud, root);
	CHECK(system(path) == 0);
	CHECK(!TC_hasClock("miyoomini", ud, root)); // Plus, but no enable-rtc
	snprintf(path, sizeof(path), "touch %s%s/enable-rtc", root, ud);
	CHECK(system(path) == 0);
	CHECK(TC_hasClock("miyoomini", ud, root));
	snprintf(path, sizeof(path), "rm %s/customer/app/axp_test", root);
	CHECK(system(path) == 0);
	CHECK(!TC_hasClock("miyoomini", ud, root)); // enable-rtc on a Mini without a clock

	snprintf(path, sizeof(path), "rm -rf %s", root);
	CHECK(system(path) == 0);

	TC_Config c, e;
	TC_defaultConfig(&c);
	TC_effectiveConfig(&c, 0, &e);
	CHECK(e.daily_limit == 0 && e.play_limit == 20 && e.rest_time == 2);
	CHECK(c.daily_limit == 100);
	TC_effectiveConfig(&c, 1, &e);
	CHECK(e.daily_limit == 100);
}

static void test_time_zone(void) {
	// 2026-12-11 23:30 UTC
	struct tm tm = {0};
	tm.tm_year = 2026 - 1900; tm.tm_mon = 11; tm.tm_mday = 11; tm.tm_hour = 23; tm.tm_min = 30;
	time_t t = timegm(&tm);
	char day[16];

	TC_useTimeZone(0);
	TC_dayKey(t, day, sizeof(day)); CHECK(!strcmp(day, "2026-12-11"));
	TC_useTimeZone(60); // UTC+1: already midnight
	TC_dayKey(t, day, sizeof(day)); CHECK(!strcmp(day, "2026-12-12"));
	TC_useTimeZone(-5 * 60);
	TC_dayKey(t, day, sizeof(day)); CHECK(!strcmp(day, "2026-12-11"));

	// a day counted in a fixed zone ignores the device's zone
	TC_useTimeZone(60);
	setenv("TZ", "Pacific/Kiritimati", 1); tzset(); // UTC+14
	TC_dayKey(t - 3 * 3600, day, sizeof(day)); CHECK(!strcmp(day, "2026-12-11"));
	CHECK(TC_localTimeZone(t) == 14 * 60);
	unsetenv("TZ"); tzset();

	// stored in the config, local time if absent or nonsense
	char dir[] = "/tmp/tc_tz_XXXXXX";
	CHECK(mkdtemp(dir) != NULL);
	TC_Config c, d;
	TC_defaultConfig(&c);
	CHECK(c.utc_offset == TC_LOCAL_TIME);
	CHECK(TC_saveConfig(dir, &c) && TC_loadConfig(dir, &d) && d.utc_offset == TC_LOCAL_TIME);
	c.utc_offset = -330;
	CHECK(TC_saveConfig(dir, &c) && TC_loadConfig(dir, &d) && d.utc_offset == -330);
	char path[256];
	snprintf(path, sizeof(path), "echo utc_offset=99999 > %s/%s", dir, TC_CONFIG_FILE);
	CHECK(system(path) == 0);
	CHECK(TC_loadConfig(dir, &d) && d.utc_offset == TC_LOCAL_TIME);
	snprintf(path, sizeof(path), "rm -rf %s", dir);
	CHECK(system(path) == 0);

	TC_useTimeZone(TC_LOCAL_TIME);
}

int main(void) {
	test_defaults();
	test_session_then_rest();
	test_daily_limit();
	test_daily_shorter_than_session();
	test_voluntary_break_resets_session();
	test_no_limits();
	test_session_limit_without_rest();
	test_clock_moved_back();
	test_date_moved_back_keeps_daily();
	test_start_new_day();
	test_files();
	test_format();
	test_has_clock();
	test_time_zone();
	if (failures) { printf("%d check(s) failed\n", failures); return 1; }
	printf("all tests passed\n");
	return 0;
}
