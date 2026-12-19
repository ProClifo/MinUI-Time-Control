#!/usr/bin/env python3
"""Applies Time Control's changes to minarch, MinUI's or NextUI's.

    patches/apply-timecontrol.py <checkout> minui|nextui

Edits minarch's sources and makefile in place, so that minarch includes
src/minarch/tc_minarch.c (Time Control's logic, shared by both) and draws
the countdown over the game. Each change is anchored on a piece of the
original code; if an anchor isn't found exactly once (a release changed that
code), it stops with an error. Works with or without Easier Saving's patch
(scripts/build.sh applies that first).

scripts/build.sh copies tc_minarch.c and src/common/timecontrol.[ch] into
workspace/all/minarch.
"""
import os
import sys

root, os_name = sys.argv[1], sys.argv[2]
minarch_dir = os.path.join(root, "workspace/all/minarch")
files = {}


def load(name):
    if name not in files:
        files[name] = open(os.path.join(minarch_dir, name)).read()


def rep(name, old, new, count=1):
    load(name)
    n = files[name].count(old)
    if n != count:
        sys.exit("apply-timecontrol: in %s, anchor found %d times, expected %d:\n%s" % (name, n, count, old[:200]))
    files[name] = files[name].replace(old, new)


# What happens when the game is blocked or a limit is reached, see tc_minarch.c
MINUI_PLATFORM = r'''
// Time Control: MinUI specifics //////////////////////////

static void TC_platformSaveGame(void) {
	if (thread_video) {
		pthread_mutex_lock(&core_mx);
		should_run_core = 0;
		pthread_mutex_unlock(&core_mx);
		SDL_Delay(250); // let the core thread finish the frame it is running
	}
	SRAM_write();
	RTC_write();
	Menu_saveState();
}

static void TC_platformBeginMessage(int in_game) {
	if (!in_game) return;
	if (screen->w!=DEVICE_WIDTH || screen->h!=DEVICE_HEIGHT) {
		screen = GFX_resize(DEVICE_WIDTH,DEVICE_HEIGHT,DEVICE_PITCH);
	}
	GFX_setEffect(EFFECT_NONE);
	GFX_setVsync(VSYNC_STRICT);
}

static void TC_platformEndMessage(void) {}

#include "tc_minarch.c"

'''

NEXTUI_PLATFORM = r'''
// Time Control: NextUI specifics /////////////////////////

static void TC_platformSaveGame(void) {
	newScreenshot = 1; // same as the Save & Quit shortcut
	Menu_saveState();  // in-game save data is written when the core quits
}

static void TC_platformBeginMessage(int in_game) {
	if (in_game) {
		// as the in-game menu does before drawing
		GFX_clearShaders();
		if (screen->w!=DEVICE_WIDTH || screen->h!=DEVICE_HEIGHT) {
			screen = GFX_resize(DEVICE_WIDTH,DEVICE_HEIGHT,DEVICE_PITCH);
		}
		GFX_setEffect(EFFECT_NONE);
		GFX_clearAll();
	}
	GFX_setMode(MODE_MAIN); // as Menu_message does
}

static void TC_platformEndMessage(void) {
	GFX_setMode(MODE_MENU);
}

#include "tc_minarch.c"

'''

NEXTUI_OVERLAY = r'''
// Time Control: countdown overlay ////////////////////////

char tc_overlay[16] = ""; // text to show, empty = hidden
int tc_overlay_urgent = 0; // final minute: draw in yellow

// Draws the countdown into the top-right corner of the frame (NextUI's RGBA
// copy of it, before scaling, like the debug HUD).
static void TC_blitOverlay(uint32_t* data, int stride, int width, int height) {
	if (!tc_overlay[0] || !data) return;

	int scale = width >= 480 ? 2 : 1;
	int len = strlen(tc_overlay);
	int w = ((DEBUG_CHAR_WIDTH + LETTERSPACING) * len - LETTERSPACING + 2) * scale;
	int h = (DEBUG_CHAR_HEIGHT + 2) * scale;
	int margin = 2 * scale;
	int ox = width - w - margin - renderer.src_x;
	int oy = margin + renderer.src_y;
	if (ox < 0 || oy < 0 || ox + w > width || oy + h > height) return;

	uint32_t color = tc_overlay_urgent ? 0xFF00FFFF : 0xFFFFFFFF; // yellow : white (0xAABBGGRR)
	fillRect(ox, oy, w, h, 0xFF000000, data, stride);
	for (int i = 0; i < len; i++) {
		const char* glyph = bitmap_font[(unsigned char)tc_overlay[i]];
		if (!glyph) continue;
		int gx = ox + (1 + i * (DEBUG_CHAR_WIDTH + LETTERSPACING)) * scale;
		int gy = oy + scale;
		for (int cy = 0; cy < DEBUG_CHAR_HEIGHT; cy++) {
			for (int cx = 0; cx < DEBUG_CHAR_WIDTH; cx++) {
				if (glyph[cy * DEBUG_CHAR_WIDTH + cx] != '1') continue;
				for (int sy = 0; sy < scale; sy++) {
					uint32_t* px = data + (gy + cy * scale + sy) * stride + gx + cx * scale;
					for (int sx = 0; sx < scale; sx++) px[sx] = color;
				}
			}
		}
	}
}

void drawGauge('''



def minui_rep(old, new):
    if os_name == "minui":
        rep("minarch.c", old, new)


def nextui_rep(name, old, new):
    if os_name == "nextui":
        rep(name, old, new)


# MinUI ////////////////////////////////////////////////////////////////

minui_rep('#include "scaler.h"\n', '#include "scaler.h"\n#include "timecontrol.h"\n')

minui_rep('''		"     ",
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

MINUI_OVERLAY = r'''
// Time Control: countdown overlay ////////////////////////

char tc_overlay[16] = ""; // text to show, empty = hidden
int tc_overlay_urgent = 0; // final minute: draw in yellow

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
minui_rep('\nstatic void video_refresh_callback_main(', MINUI_OVERLAY)

minui_rep('''	if (downsample) {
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

minui_rep('int main(int argc , char* argv[]) {', MINUI_PLATFORM + 'int main(int argc , char* argv[]) {')


minui_rep('''	if (!HAS_POWER_BUTTON) PWR_disableSleep();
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

minui_rep('''		if (show_menu) Menu_loop();
		
		if (toggle_thread) {''', '''		TC_tick();
		if (show_menu) Menu_loop();
		if (quit) break;
		
		if (toggle_thread) {''')

minui_rep('''	Menu_quit();
	QuitSettings();
	
finish:''', '''	TC_saveNow();
	Menu_quit();
	QuitSettings();
	
finish:''')

if os_name == "minui":
    rep("makefile", "SOURCE = $(TARGET).c ../common/scaler.c",
        "SOURCE = $(TARGET).c timecontrol.c ../common/scaler.c")

# NextUI ///////////////////////////////////////////////////////////////

# countdown, drawn into NextUI's RGBA copy of each frame
nextui_rep("ma_video.c", "\nvoid drawGauge(", NEXTUI_OVERLAY)
nextui_rep("ma_video.c", '''		data = rgbaData;
		lastframe = data;
''', '''		data = rgbaData;
		lastframe = data;
		TC_blitOverlay(rgbaData, width, width, height);
''')

nextui_rep("minarch.c", "#define PWR_UPDATE_FREQ 5\n", NEXTUI_PLATFORM + "#define PWR_UPDATE_FREQ 5\n")
nextui_rep("minarch.c", '''	MSG_init();
	IMG_Init(IMG_INIT_PNG);
''', '''	MSG_init();
	IMG_Init(IMG_INIT_PNG);
	if (!TC_init()) {
		MSG_quit();
		PWR_quit();
		VIB_quit();
		PAD_quit();
		GFX_quit();
		return EXIT_SUCCESS;
	}
''')
# after everything that might save this frame (eg. Easier Saving's Save Interval)
nextui_rep("minarch.c", "\t\tif (show_menu) {\n\t\t\tPWR_updateFrequency(PWR_UPDATE_FREQ,1);",
           "\t\tTC_tick();\n\t\tif (show_menu) {\n\t\t\tPWR_updateFrequency(PWR_UPDATE_FREQ,1);")
nextui_rep("minarch.c", "\tPLAT_clearTurbo();\n\n\tMenu_quit();", "\tPLAT_clearTurbo();\n\n\tTC_saveNow();\n\tMenu_quit();")
if os_name == "nextui":
    rep("makefile", "SOURCE = $(TARGET).c ma_cheats.c", "SOURCE = $(TARGET).c timecontrol.c ma_cheats.c")
    rep("makefile", '''CFLAGS  += $(INCDIR) -DPLATFORM=\\"$(PLATFORM)\\" -std=gnu99''',
        '''CFLAGS  += $(INCDIR) -DPLATFORM=\\"$(PLATFORM)\\" -std=gnu99 -DTC_NEXTUI''')

if os_name not in ("minui", "nextui"):
    sys.exit("apply-timecontrol: OS must be minui or nextui")
for name, text in files.items():
    open(os.path.join(minarch_dir, name), "w").write(text)
print("apply-timecontrol: done (%s)" % os_name)
