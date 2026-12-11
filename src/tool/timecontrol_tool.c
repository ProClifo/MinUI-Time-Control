// Time Control settings tool for MinUI.
//
// Lets a parent change the play limits used by the patched minarch:
//   Play time   minutes of consecutive play before a break
//   Break time  minutes the break lasts
//   Daily time  minutes of play per day
// plus a "reset today" action, and the saving options from Easier Saving
// (https://github.com/ProClifo/NextUI-Easier-Saving), whose changes are
// built into the same minarch and minui. Access control is MinUI's simple
// mode, which hides the Tools folder.

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <sys/stat.h>
#include <msettings.h>

#include "defines.h"
#include "api.h"
#include "utils.h"
#include "timecontrol.h"
#include "easiersaving.h"

#define COUNT(a) (int)(sizeof(a) / sizeof((a)[0]))

static const int play_values[]  = { 0, 5, 10, 15, 20, 25, 30, 40, 45, 50, 60, 75, 90, 120, 150, 180 };
static const int rest_values[]  = { 0, 1, 2, 3, 4, 5, 10, 15, 20, 30, 45, 60 };
static const int daily_values[] = { 0, 15, 30, 45, 60, 75, 90, 100, 120, 150, 180, 240, 300, 360, 480 };

enum {
	ROW_PLAY,
	ROW_REST,
	ROW_DAILY,
	ROW_RESET,
	// Easier Saving options, stored in its own settings file
	ROW_HIDE_SAVE_LOAD,
	ROW_SAVE_AND_QUIT,
	ROW_QUICKSAVE_TO_SLOT,
	ROW_ALWAYS_RESUME,
	ROW_MENU_RESET,
	ROW_LOW_BATTERY_SAVE,
	ROW_SAVE_INTERVAL,
	ROW_COUNT,
};

#define VISIBLE_ROWS (MAIN_ROW_COUNT - 1) // the top row is the status line

static const struct {
	char* label;
	char* help; // shown in the status line while selected
	int opt;
} es_rows[] = {
	[ROW_HIDE_SAVE_LOAD]    = { "Hide Save & Load",      "No Save and Load in the in-game menu",   ES_HIDE_SAVE_LOAD },
	[ROW_SAVE_AND_QUIT]     = { "Save & Quit",           "Quit saves to the current slot first",   ES_SAVE_AND_QUIT },
	[ROW_QUICKSAVE_TO_SLOT] = { "Quicksave to Slot",     "Sleep/power-off save goes to the slot",  ES_QUICKSAVE_TO_SLOT },
	[ROW_ALWAYS_RESUME]     = { "Always Resume",         "A resumes games that have a save",       ES_ALWAYS_RESUME },
	[ROW_MENU_RESET]        = { "Reset in In-Game Menu", "Adds Reset to the in-game menu",         ES_MENU_RESET },
	[ROW_LOW_BATTERY_SAVE]  = { "Low Battery Save",      "Saves at 10% and 5% battery",            ES_LOW_BATTERY_SAVE },
	[ROW_SAVE_INTERVAL]     = { "Save Interval",         "Saves to the current slot this often",   ES_SAVE_INTERVAL },
};

static int isEasierSavingRow(int row) {
	return row >= ROW_HIDE_SAVE_LOAD && row < ROW_COUNT;
}

static SDL_Surface* screen;
static char tc_dir[256];
static TC_Config config;

///////////////////////////////

// Next value in `list` after (dir>0) or before (dir<0) `current`. Works even
// if `current` was hand-edited to a value that isn't in the list.
static int stepValue(const int* list, int count, int current, int dir) {
	if (dir > 0) {
		for (int i = 0; i < count; i++) if (list[i] > current) return list[i];
		return list[count - 1];
	}
	for (int i = count - 1; i >= 0; i--) if (list[i] < current) return list[i];
	return list[0];
}

static void formatMinutes(int minutes, char* out, int size) {
	if (!minutes) snprintf(out, size, "Off");
	else snprintf(out, size, "%i min", minutes);
}

static void blitText(TTF_Font* f, const char* str, SDL_Color color, int x, int y, int align_right) {
	SDL_Surface* text = TTF_RenderUTF8_Blended(f, str, color);
	if (!text) return;
	if (align_right) x -= text->w;
	SDL_BlitSurface(text, NULL, screen, &(SDL_Rect){ x, y });
	SDL_FreeSurface(text);
}

static void showMessage(char* msg, char* button, int timeout_ms) {
	PAD_reset();
	uint32_t start = SDL_GetTicks();
	int dirty = 1;
	while (1) {
		GFX_startFrame();
		PAD_poll();
		if (button && (PAD_justPressed(BTN_A) || PAD_justPressed(BTN_B))) break;
		if (timeout_ms && SDL_GetTicks() - start >= (uint32_t)timeout_ms) break;
		PWR_update(&dirty, NULL, NULL, NULL);
		if (dirty) {
			GFX_clear(screen);
			GFX_blitMessage(font.large, msg, screen, &(SDL_Rect){ 0, 0, screen->w, screen->h - SCALE1(PADDING + PILL_SIZE + PADDING) });
			if (button) GFX_blitButtonGroup((char*[]){ "A", button, NULL }, 1, screen, 1);
			GFX_flip(screen);
			dirty = 0;
		}
		else GFX_sync();
	}
	PAD_reset();
}

// Returns 1 if confirmed with A, 0 if cancelled with B.
static int confirm(char* msg, char* action) {
	PAD_reset();
	int dirty = 1;
	int result = 0;
	while (1) {
		GFX_startFrame();
		PAD_poll();
		if (PAD_justPressed(BTN_A)) { result = 1; break; }
		if (PAD_justPressed(BTN_B)) break;
		PWR_update(&dirty, NULL, NULL, NULL);
		if (dirty) {
			GFX_clear(screen);
			GFX_blitMessage(font.large, msg, screen, &(SDL_Rect){ 0, 0, screen->w, screen->h - SCALE1(PADDING + PILL_SIZE + PADDING) });
			GFX_blitButtonGroup((char*[]){ "B", "CANCEL", "A", action, NULL }, 1, screen, 1);
			GFX_flip(screen);
			dirty = 0;
		}
		else GFX_sync();
	}
	PAD_reset();
	return result;
}

static void resetToday(void) {
	if (!confirm("Reset today's play time\nand end any break?", "RESET")) return;
	time_t now = time(NULL);
	TC_State state;
	TC_loadState(tc_dir, &state, now);
	TC_startNewDay(&state, now);
	TC_saveState(tc_dir, &state);
	showMessage("Today's play time was reset.", NULL, 1500);
}

///////////////////////////////

static void statusText(char* out, int size) {
	time_t now = time(NULL);
	TC_State state;
	TC_loadState(tc_dir, &state, now);
	TC_update(&state, &config, now);

	int seconds;
	int status = TC_check(&state, &config, now, &seconds);
	int used = state.day_played / 60;

	char today[48];
	if (config.daily_limit) snprintf(today, sizeof(today), "Today %i/%i min", used, config.daily_limit);
	else snprintf(today, sizeof(today), "Today %i min", used);

	if (status == TC_BLOCK_REST) {
		char left[16];
		TC_formatTime(seconds, left, sizeof(left));
		snprintf(out, size, "%s, break %s", today, left);
	}
	else snprintf(out, size, "%s", today);
}

static void rowText(int row, char** label, char* value, int size) {
	value[0] = '\0';
	switch (row) {
		case ROW_PLAY:  *label = "Play time";   formatMinutes(config.play_limit, value, size); break;
		case ROW_REST:  *label = "Break time";  formatMinutes(config.rest_time, value, size); break;
		case ROW_DAILY: *label = "Daily time";  formatMinutes(config.daily_limit, value, size); break;
		case ROW_RESET: *label = "Reset today"; break;
		default:
			if (isEasierSavingRow(row)) {
				int opt = es_rows[row].opt;
				*label = es_rows[row].label;
				if (opt == ES_SAVE_INTERVAL) snprintf(value, size, "%s", ES_save_interval_labels[ES_get(opt)]);
				else snprintf(value, size, "%s", ES_get(opt) ? "On" : "Off");
			}
			break;
	}
}

static int* rowValue(int row) {
	switch (row) {
		case ROW_PLAY:  return &config.play_limit;
		case ROW_REST:  return &config.rest_time;
		case ROW_DAILY: return &config.daily_limit;
	}
	return NULL;
}

// dir: -1 / +1 step through the row's values; 0 = step up, wrapping to Off
static void changeValue(int row, int dir) {
	if (isEasierSavingRow(row)) {
		int opt = es_rows[row].opt;
		int max = ES_max(opt);
		int next = ES_get(opt) + (dir ? dir : 1);
		if (dir) next = next < 0 ? 0 : next > max ? max : next; // left/right stop at the ends
		else if (next > max) next = 0; // A wraps
		ES_set(opt, next);
		ES_save();
		return;
	}
	int* value = rowValue(row);
	if (!value) return;
	const int* list;
	int count;
	switch (row) {
		case ROW_PLAY:  list = play_values;  count = COUNT(play_values);  break;
		case ROW_REST:  list = rest_values;  count = COUNT(rest_values);  break;
		default:        list = daily_values; count = COUNT(daily_values); break;
	}
	int next = stepValue(list, count, *value, dir ? dir : +1);
	if (!dir && next == *value) next = 0;
	*value = next;
	TC_saveConfig(tc_dir, &config);
}

int main(int argc, char* argv[]) {
	PWR_setCPUSpeed(CPU_SPEED_MENU);

	screen = GFX_init(MODE_MAIN);
	PAD_init();
	PWR_init();
	InitSettings();

	snprintf(tc_dir, sizeof(tc_dir), "%s/timecontrol", USERDATA_PATH);
	mkdir(tc_dir, 0755);
	if (!TC_loadConfig(tc_dir, &config)) TC_saveConfig(tc_dir, &config); // write the defaults

	int inactive = getenv("TC_INACTIVE") != NULL;

	ES_load();

	int selected = 0;
	int top = 0; // first visible row
	int dirty = 1;
	int show_setting = 0;
	int quit = 0;
	char status[96] = "";
	uint32_t status_at = 0;

	while (!quit) {
		GFX_startFrame();
		PAD_poll();

		if (PAD_justRepeated(BTN_UP)) {
			selected = (selected + ROW_COUNT - 1) % ROW_COUNT;
			status_at = 0;
			dirty = 1;
		}
		else if (PAD_justRepeated(BTN_DOWN)) {
			selected = (selected + 1) % ROW_COUNT;
			status_at = 0;
			dirty = 1;
		}
		else if (PAD_justRepeated(BTN_LEFT)) {
			changeValue(selected, -1);
			dirty = 1;
		}
		else if (PAD_justRepeated(BTN_RIGHT)) {
			changeValue(selected, +1);
			dirty = 1;
		}
		else if (PAD_justPressed(BTN_A)) {
			if (selected == ROW_RESET) resetToday();
			else changeValue(selected, 0); // A cycles forward, wrapping to Off
			status_at = 0;
			dirty = 1;
		}
		else if (PAD_justPressed(BTN_B)) {
			quit = 1;
		}

		PWR_update(&dirty, &show_setting, NULL, NULL);

		// refresh the status line once a second (break countdown)
		if (!status_at || SDL_GetTicks() - status_at >= 1000) {
			char next[96];
			if (inactive) snprintf(next, sizeof(next), "Not active - see README");
			else if (isEasierSavingRow(selected)) snprintf(next, sizeof(next), "%s", es_rows[selected].help);
			else statusText(next, sizeof(next));
			if (strcmp(next, status)) {
				strcpy(status, next);
				dirty = 1;
			}
			status_at = SDL_GetTicks();
		}

		// keep the selected row on screen
		if (selected < top) top = selected;
		if (selected >= top + VISIBLE_ROWS) top = selected - VISIBLE_ROWS + 1;

		if (dirty) {
			GFX_clear(screen);

			GFX_blitHardwareGroup(screen, show_setting);

			// status line, top left (beside the battery)
			blitText(font.small, status, inactive ? COLOR_WHITE : COLOR_GRAY,
				SCALE1(PADDING + BUTTON_PADDING), SCALE1(PADDING + 8), 0);

			int width = screen->w - SCALE1(PADDING * 2);
			for (int row = top; row < ROW_COUNT && row < top + VISIBLE_ROWS; row++) {
				char* label;
				char value[32];
				rowText(row, &label, value, sizeof(value));

				int x = SCALE1(PADDING);
				int y = SCALE1(PADDING + (row - top + 1) * PILL_SIZE);
				SDL_Color label_color = COLOR_WHITE;
				SDL_Color value_color = COLOR_LIGHT_TEXT;
				if (row == selected) {
					GFX_blitPill(ASSET_WHITE_PILL, screen, &(SDL_Rect){ x, y, width, SCALE1(PILL_SIZE) });
					label_color = COLOR_BLACK;
					value_color = COLOR_BLACK;
				}
				blitText(font.large, label, label_color, x + SCALE1(BUTTON_PADDING), y + SCALE1(4), 0);
				if (value[0]) {
					char shown[40];
					int is_value = row != ROW_RESET;
					snprintf(shown, sizeof(shown), (row == selected && is_value) ? "< %s >" : "%s", value);
					blitText(font.large, shown, value_color, x + width - SCALE1(BUTTON_PADDING), y + SCALE1(4), 1);
				}
			}

			if (show_setting) GFX_blitHardwareHints(screen, show_setting);

			char* action = selected == ROW_RESET ? "RESET"
				: isEasierSavingRow(selected) && es_rows[selected].opt != ES_SAVE_INTERVAL ? "TOGGLE"
				: "CHANGE";
			GFX_blitButtonGroup((char*[]){ "B", "BACK", "A", action, NULL }, 1, screen, 1);

			GFX_flip(screen);
			dirty = 0;
		}
		else GFX_sync();
	}

	QuitSettings();
	PWR_quit();
	PAD_quit();
	GFX_quit();

	return EXIT_SUCCESS;
}
