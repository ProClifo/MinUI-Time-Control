// Time Control: parent code entry screen, shared by the settings tool and
// the patched minarch. Header-only; include after MinUI's defines.h and
// api.h (it uses MinUI's GFX_/PAD_/PWR_ functions).

#ifndef TIMECONTROL_UI_H
#define TIMECONTROL_UI_H

#include "timecontrol.h"

// Seconds code entry is locked after a wrong code, so guessing all
// 10,000 codes would take days.
#define TC_CODE_LOCK_SECONDS 30

// Reads TC_PIN_LENGTH button presses into `out` (letters as stored in
// TC_Config.pin). Returns 0 if cancelled with MENU.
static int TC_enterCode(SDL_Surface* dst, char* title, char* out) {
	static const struct { int btn; char letter; } keys[] = {
		{ BTN_UP, 'U' }, { BTN_DOWN, 'D' }, { BTN_LEFT, 'L' }, { BTN_RIGHT, 'R' },
		{ BTN_A, 'A' }, { BTN_B, 'B' }, { BTN_X, 'X' }, { BTN_Y, 'Y' },
		{ BTN_L1, 'l' }, { BTN_R1, 'r' },
	};
	int len = 0;
	int dirty = 1;
	out[0] = '\0';
	PAD_reset();
	while (len < TC_PIN_LENGTH) {
		GFX_startFrame();
		PAD_poll();
		if (PAD_justPressed(BTN_MENU)) {
			PAD_reset();
			return 0;
		}
		for (int i = 0; i < (int)(sizeof(keys) / sizeof(keys[0])); i++) {
			if (PAD_justPressed(keys[i].btn)) {
				out[len++] = keys[i].letter;
				out[len] = '\0';
				dirty = 1;
				break;
			}
		}
		PWR_update(&dirty, NULL, NULL, NULL);
		if (dirty) {
			char msg[256];
			char dots[TC_PIN_LENGTH * 2];
			for (int i = 0; i < TC_PIN_LENGTH; i++) {
				dots[i * 2] = i < len ? '*' : '_';
				dots[i * 2 + 1] = i + 1 < TC_PIN_LENGTH ? ' ' : '\0';
			}
			snprintf(msg, sizeof(msg), "%s\n \n%s", title, dots);
			GFX_clear(dst);
			GFX_blitMessage(font.large, msg, dst, &(SDL_Rect){ 0, 0, dst->w, dst->h - SCALE1(PADDING + PILL_SIZE + PADDING) });
			GFX_blitButtonGroup((char*[]){ "MENU", "CANCEL", NULL }, 0, dst, 0);
			GFX_flip(dst);
			dirty = 0;
		}
		else GFX_sync();
	}
	SDL_Delay(200); // let the last dot show
	PAD_reset();
	return 1;
}

// Asks for the parent code, enforcing the lock after a wrong code (kept in
// `state`, which the caller saves). Returns 1 if the right code was entered.
// On failure, `why` (if given) says what happened, for a message.
static int TC_checkParentCode(SDL_Surface* dst, const TC_Config* config, TC_State* state, char* why, int why_size) {
	time_t now = time(NULL);
	if (why) why[0] = '\0';
	if (state->code_locked_until > now + TC_CODE_LOCK_SECONDS) state->code_locked_until = now + TC_CODE_LOCK_SECONDS; // clock moved back
	if (state->code_locked_until > now) {
		if (why) snprintf(why, why_size, "Wrong code entered.\nTry again in %i seconds.", (int)(state->code_locked_until - now));
		return 0;
	}
	char code[TC_PIN_LENGTH + 1];
	if (!TC_enterCode(dst, "Enter the parent code", code)) return 0;
	if (!strcmp(code, config->pin)) {
		state->code_locked_until = 0;
		return 1;
	}
	state->code_locked_until = time(NULL) + TC_CODE_LOCK_SECONDS;
	if (why) snprintf(why, why_size, "Wrong code.\nTry again in %i seconds.", TC_CODE_LOCK_SECONDS);
	return 0;
}

#endif
