// Time Control's part of minarch, shared by MinUI and NextUI. It is
// included into minarch.c by patches/apply-timecontrol.py, after these,
// which differ between the two and are defined by the patch:
//
//   char tc_overlay[16];   countdown text drawn over the game, "" = none
//   int tc_overlay_urgent; final minute: drawn in yellow
//   void TC_platformSaveGame(void);         save like "Save & Quit"
//   void TC_platformBeginMessage(int in_game); get the screen ready for a message
//   void TC_platformEndMessage(void);        undo that before the game starts
//
// It counts play time, blocks the game during a break or once the daily
// time is used up, and saves and quits when a limit is reached.

#include <pthread.h>
#include <sys/stat.h>
#include "timecontrol.h"

extern char tc_overlay[16];
extern int tc_overlay_urgent;

static char tc_dir[256];
static TC_Config tc_config;
static TC_State tc_state;
static int tc_enabled = 0;
static uint32_t tc_last_tick = 0; // SDL ticks at the last tick
static uint32_t tc_carry_ms = 0;  // played time not yet counted
static int tc_unsaved = 0;        // seconds counted since the last save

// Saving waits for the SD card, which can take long enough on a slow card
// to drop a frame, so saves during play happen on a background thread.
static pthread_mutex_t tc_save_mx = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t tc_save_cv = PTHREAD_COND_INITIALIZER;
static TC_State tc_save_copy;   // what the thread writes next
static int tc_save_pending = 0; // tc_save_copy is waiting to be written
static int tc_save_busy = 0;    // the thread is writing
static int tc_save_thread = 0;  // the thread is running

static void* TC_saveThread(void* arg) {
	pthread_mutex_lock(&tc_save_mx);
	while (1) {
		while (!tc_save_pending) pthread_cond_wait(&tc_save_cv, &tc_save_mx);
		TC_State copy = tc_save_copy;
		tc_save_pending = 0;
		tc_save_busy = 1;
		pthread_mutex_unlock(&tc_save_mx);
		
		if (!TC_saveState(tc_dir, &copy)) LOG_info("Time Control: could not save %s/%s\n", tc_dir, TC_STATE_FILE);
		
		pthread_mutex_lock(&tc_save_mx);
		tc_save_busy = 0;
		pthread_cond_broadcast(&tc_save_cv);
	}
	return NULL;
}

// Save without waiting (during play).
static void TC_save(void) {
	if (!tc_enabled) return;
	tc_unsaved = 0;
	if (!tc_save_thread) {
		pthread_t pt;
		tc_save_thread = pthread_create(&pt, NULL, &TC_saveThread, NULL)==0;
		if (tc_save_thread) pthread_detach(pt);
		else {
			TC_saveState(tc_dir, &tc_state);
			return;
		}
	}
	pthread_mutex_lock(&tc_save_mx);
	tc_save_copy = tc_state;
	tc_save_pending = 1;
	pthread_cond_broadcast(&tc_save_cv);
	pthread_mutex_unlock(&tc_save_mx);
}

// Save and wait until it is on the card (before quitting or a message).
static void TC_saveNow(void) {
	if (!tc_enabled) return;
	tc_unsaved = 0;
	if (tc_save_thread) {
		pthread_mutex_lock(&tc_save_mx);
		while (tc_save_pending || tc_save_busy) pthread_cond_wait(&tc_save_cv, &tc_save_mx);
		pthread_mutex_unlock(&tc_save_mx);
	}
	if (!TC_saveState(tc_dir, &tc_state)) LOG_info("Time Control: could not save %s/%s\n", tc_dir, TC_STATE_FILE);
}

static void TC_updateOverlay(time_t now) {
	int seconds;
	int status = TC_check(&tc_state, &tc_config, now, &seconds);
	if (status==TC_OK && seconds>=0 && seconds<=TC_WARN_SECONDS) {
		TC_formatTime(seconds, tc_overlay, sizeof(tc_overlay));
		tc_overlay_urgent = seconds <= 60;
	}
	else tc_overlay[0] = '\0';
}

static void TC_drawMessage(char* msg, char* button) {
	GFX_clear(screen);
	GFX_blitMessage(font.large, msg, screen, &(SDL_Rect){0,0,screen->w,screen->h-SCALE1(PADDING + PILL_SIZE + PADDING)});
	if (button) GFX_blitButtonGroup((char*[]){ "A",button, NULL }, 1, screen, 1);
	GFX_flip(screen);
}

static void TC_blockedMessage(int status, int seconds, char* msg, int size) {
	char time_left[16];
	if (status==TC_BLOCK_REST) {
		TC_formatTime(seconds, time_left, sizeof(time_left));
		snprintf(msg, size, "Time for a break!\n \nYou can play again in %s.", time_left);
	}
	else {
		snprintf(msg, size, "That's all for today!\n \nYou have played your %i minutes.", tc_config.daily_limit);
	}
}

// Called before the game is loaded. Returns 1 if the game may start.
static int TC_init(void) {
	snprintf(tc_dir, sizeof(tc_dir), "%s/timecontrol", USERDATA_PATH);
	mkdir(tc_dir, 0755);
	
	time_t now = time(NULL);
	TC_Config stored;
	TC_loadConfig(tc_dir, &stored);
	int has_clock = TC_hasClock(PLATFORM, USERDATA_PATH, "");
	TC_effectiveConfig(&stored, has_clock, &tc_config); // no clock: no daily limit
	TC_useTimeZone(stored.utc_offset);
	TC_loadState(tc_dir, &tc_state, now);
	TC_update(&tc_state, &tc_config, now);
	tc_enabled = 1;
	
	int seconds;
	int status = TC_check(&tc_state, &tc_config, now, &seconds);
	LOG_info("Time Control: active (play %i min, break %i min, daily %i min%s; today %i s, session %i s; status %i, %i s)\n",
		tc_config.play_limit, tc_config.rest_time, tc_config.daily_limit, has_clock ? "" : " (no clock)",
		tc_state.day_played, tc_state.session_played, status, seconds);
	if (status==TC_OK) {
		TC_saveNow();
		TC_updateOverlay(now);
		tc_last_tick = SDL_GetTicks();
		return 1;
	}
	
	// Blocked: explain why, with a live countdown during a break. If the
	// break ends while this is showing, the player may start the game.
	TC_platformBeginMessage(0);
	int dirty = 1;
	int last_seconds = -1;
	int last_status = -1;
	char msg[256];
	while (1) {
		GFX_startFrame();
		PAD_poll();
		
		now = time(NULL);
		TC_update(&tc_state, &tc_config, now);
		status = TC_check(&tc_state, &tc_config, now, &seconds);
		
		if (status==TC_OK) {
			if (PAD_justPressed(BTN_A)) {
				TC_platformEndMessage();
				TC_saveNow();
				TC_updateOverlay(now);
				tc_last_tick = SDL_GetTicks();
				return 1;
			}
			if (PAD_justPressed(BTN_B)) break;
		}
		else if (PAD_justPressed(BTN_A) || PAD_justPressed(BTN_B)) break;
		
		PWR_update(&dirty, NULL, NULL, NULL);
		
		if (status!=last_status || (status==TC_BLOCK_REST && seconds!=last_seconds)) dirty = 1;
		last_status = status;
		last_seconds = seconds;
		
		if (dirty) {
			if (status==TC_OK) TC_drawMessage("Break is over!\n \nPress A to play.", "PLAY");
			else {
				TC_blockedMessage(status, seconds, msg, sizeof(msg));
				TC_drawMessage(msg, "OKAY");
			}
			dirty = 0;
		}
		else GFX_sync();
	}
	TC_platformEndMessage();
	TC_saveNow();
	return 0;
}

// A limit was reached during play: save the game the same way the OS's own
// "Save & Quit" does (so it can be resumed with X), explain, then quit.
static void TC_timeUp(int status) {
	tc_overlay[0] = '\0';
	
	TC_platformSaveGame();
	sync();
	
	TC_platformBeginMessage(1);
	PAD_reset();
	
	char msg[256];
	if (status==TC_BLOCK_REST && tc_config.rest_time) {
		snprintf(msg, sizeof(msg), "Time for a break!\n \nYour game has been saved.\nPlay again in %i minute%s.", tc_config.rest_time, tc_config.rest_time==1?"":"s");
	}
	else if (status==TC_BLOCK_REST) {
		snprintf(msg, sizeof(msg), "Time is up!\n \nYour game has been saved.");
	}
	else {
		snprintf(msg, sizeof(msg), "That's all for today!\n \nYour game has been saved.");
	}
	TC_drawMessage(msg, "OKAY");
	
	uint32_t shown = SDL_GetTicks();
	while (SDL_GetTicks()-shown < 15000) { // closes by itself after 15s
		GFX_startFrame();
		PAD_poll();
		if (PAD_justPressed(BTN_A) || PAD_justPressed(BTN_B)) break;
		GFX_sync();
	}
	
	TC_platformEndMessage();
	show_menu = 0;
	quit = 1;
}

// Called once per main loop iteration while the game runs.
static void TC_tick(void) {
	if (!tc_enabled || quit) return;
	
	uint32_t ticks = SDL_GetTicks();
	uint32_t delta = ticks - tc_last_tick;
	tc_last_tick = ticks;
	if (delta > 1000) return; // paused in the menu, asleep or loading: not play
	
	tc_carry_ms += delta;
	if (tc_carry_ms < 1000) return;
	int seconds = tc_carry_ms / 1000;
	tc_carry_ms %= 1000;
	
	time_t now = time(NULL);
	TC_update(&tc_state, &tc_config, now); // eg. midnight while playing
	int status = TC_addPlay(&tc_state, &tc_config, seconds, now);
	tc_unsaved += seconds;
	
	if (status!=TC_OK) {
		TC_saveNow();
		TC_timeUp(status);
		return;
	}
	if (tc_unsaved >= 5) TC_save(); // a hard power-off loses at most this much
	TC_updateOverlay(now);
}
