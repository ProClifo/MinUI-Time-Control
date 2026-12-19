#!/usr/bin/env python3
"""Applies Time Control's changes to MinUI's minarch.

    patches/apply-timecontrol.py <MinUI checkout>

Edits workspace/all/minarch/minarch.c and its makefile in place. Each change
is anchored on a piece of the original code; if an anchor isn't found exactly
once (a MinUI release changed that code), it stops with an error and changes
nothing. Works on stock MinUI and on MinUI with Easier Saving's patch applied
(scripts/build.sh applies that first).
"""
import os
import sys

root = sys.argv[1]
minarch_c = os.path.join(root, "workspace/all/minarch/minarch.c")
makefile = os.path.join(root, "workspace/all/minarch/makefile")

s = open(minarch_c).read()


def rep(old, new, count=1):
    global s
    n = s.count(old)
    if n != count:
        sys.exit("apply-timecontrol: anchor found %d times, expected %d:\n%s" % (n, count, old[:200]))
    s = s.replace(old, new)

rep('#include "scaler.h"\n', '#include "scaler.h"\n#include "timecontrol.h"\n')

rep('''		"     ",
	};
static void blitBitmapText(''', '''		"     ",
	[':'] =
		"     "
		"     "
		"  1  "
		"  1  "
		"     "
		"     "
		"  1  "
		"  1  "
		"     ",
	};
static void blitBitmapText(''')

OVERLAY = r'''
// Time Control: countdown overlay ////////////////////////

static char tc_overlay[16] = ""; // text to show, empty = hidden
static int tc_overlay_urgent = 0; // final minute: draw in yellow

// Draws the countdown into the top-right corner of the core's frame (before
// scaling, like the debug HUD) so it works with every scaler and rotation.
static void TC_blitOverlay(uint16_t* data, int stride, int width, int height) {
	if (!tc_overlay[0] || !data) return;
	
	int scale = width >= 480 ? 2 : 1;
	int len = strlen(tc_overlay);
	int w = ((CHAR_WIDTH + LETTERSPACING) * len - LETTERSPACING + 2) * scale;
	int h = (CHAR_HEIGHT + 2) * scale;
	int margin = 2 * scale;
	int ox = width - w - margin - renderer.src_x;
	int oy = margin + renderer.src_y;
	if (ox < 0 || oy < 0 || ox + w > width || oy + h > height) return;
	
	uint16_t color = tc_overlay_urgent ? 0xFFE0 : 0xFFFF;
	for (int y = 0; y < h; y++) {
		uint16_t* row = data + (oy + y) * stride + ox;
		for (int x = 0; x < w; x++) row[x] = 0x0000;
	}
	for (int i = 0; i < len; i++) {
		const char* glyph = bitmap_font[(unsigned char)tc_overlay[i]];
		if (!glyph) continue;
		int gx = ox + (1 + i * (CHAR_WIDTH + LETTERSPACING)) * scale;
		int gy = oy + scale;
		for (int cy = 0; cy < CHAR_HEIGHT; cy++) {
			for (int cx = 0; cx < CHAR_WIDTH; cx++) {
				if (glyph[cy * CHAR_WIDTH + cx] != '1') continue;
				for (int sy = 0; sy < scale; sy++) {
					uint16_t* px = data + (gy + cy * scale + sy) * stride + gx + cx * scale;
					for (int sx = 0; sx < scale; sx++) px[sx] = color;
				}
			}
		}
	}
}

static void video_refresh_callback_main('''
rep('\nstatic void video_refresh_callback_main(', OVERLAY)

rep('''	if (downsample) {
		buffer_downsample(data,width,height,pitch*2);
		renderer.src = buffer;
	}
	else {
		renderer.src = (void*)data;
	}
	renderer.dst = screen->pixels;''', '''	if (downsample) {
		buffer_downsample(data,width,height,pitch*2);
		renderer.src = buffer;
		TC_blitOverlay((uint16_t*)buffer, pitch/2, width, height);
	}
	else {
		renderer.src = (void*)data;
		TC_blitOverlay((uint16_t*)data, pitch/2, width, height);
	}
	renderer.dst = screen->pixels;''')

LOGIC = r'''// Time Control: accounting and limits ////////////////////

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
	TC_saveNow();
	return 0;
}

// A limit was reached during play: save the game the same way MinUI's own
// "Save & Quit" does (so it can be resumed with X), explain, then quit.
static void TC_timeUp(int status) {
	tc_overlay[0] = '\0';
	
	if (thread_video) {
		pthread_mutex_lock(&core_mx);
		should_run_core = 0;
		pthread_mutex_unlock(&core_mx);
		SDL_Delay(250); // let the core thread finish the frame it is running
	}
	
	SRAM_write();
	RTC_write();
	Menu_saveState();
	sync();
	
	if (screen->w!=DEVICE_WIDTH || screen->h!=DEVICE_HEIGHT) {
		screen = GFX_resize(DEVICE_WIDTH,DEVICE_HEIGHT,DEVICE_PITCH);
	}
	GFX_setEffect(EFFECT_NONE);
	GFX_setVsync(VSYNC_STRICT);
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

int main(int argc , char* argv[]) {'''
rep('int main(int argc , char* argv[]) {', LOGIC)

rep('''	if (!HAS_POWER_BUTTON) PWR_disableSleep();
	MSG_init();
	
	// Overrides_init();
''', '''	if (!HAS_POWER_BUTTON) PWR_disableSleep();
	MSG_init();
	
	if (!TC_init()) {
		MSG_quit();
		PWR_quit();
		VIB_quit();
		PAD_quit();
		GFX_quit();
		return EXIT_SUCCESS;
	}
	
	// Overrides_init();
''')

rep('''		if (show_menu) Menu_loop();
		
		if (toggle_thread) {''', '''		TC_tick();
		if (show_menu) Menu_loop();
		if (quit) break;
		
		if (toggle_thread) {''')

rep('''	Menu_quit();
	QuitSettings();
	
finish:''', '''	TC_saveNow();
	Menu_quit();
	QuitSettings();
	
finish:''')

m = open(makefile).read()
old = "SOURCE = $(TARGET).c ../common/scaler.c"
if m.count(old) != 1:
    sys.exit("apply-timecontrol: makefile SOURCE line not found")
m = m.replace(old, "SOURCE = $(TARGET).c timecontrol.c ../common/scaler.c")

open(minarch_c, "w").write(s)
open(makefile, "w").write(m)
print("apply-timecontrol: done")
