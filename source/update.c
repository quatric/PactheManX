/* The update box of libwiiupdate, drawn with the game's own panel and fonts. */
#include "update.h"
#if !defined(PACX_PORT) && !defined(PACX_TEST)
#include <stdio.h>
#include <wiiupdate.h>
#include <input_wii.h>
#include <wiiuse/wpad.h>
#include "gfx.h"
#include "input.h"
#include "ui.h"

#define APP_VERSION "1.1.1"

static wiiupdate_popup pop;
static int open, exitNow;

void update_start(const char *argv0) {
    WIIUPDATE_SetAppPath(argv0);
    WIIUPDATE_Start("quatric", "PactheManX", APP_VERSION);
}

int update_frame(void) {
    int st = WIIUPDATE_Popup(INPUT_ButtonsDown(), &pop);
    open = st == WIIUPDATE_POPUP_OPEN;
    if (st == WIIUPDATE_POPUP_EXIT) exitNow = 1;
    return open;
}

void update_draw(void) {
    if (!open) return;
    gfx_rect(0, 0, VIEW_W, VIEW_H, 0, 0, 0, 0.6f);
    ui_panel(80, 150, 480, 180);
    ui_text_center(165, pop.title, 0, 0, 1);
    ui_text_center(205, pop.text, 2, 1, 1);
    if (pop.detail[0]) ui_text_center(235, pop.detail, 3, 1, 1);
    if (pop.progress >= 0) {
        gfx_frame(120, 245, 400, 16, 2, 1, 1, 1, 1);
        gfx_rect(122, 247, 396.0f * pop.progress / 100.0f, 12, 0.4f, 0.9f, 0.4f, 1);
    }
    ui_text_center(290, pop.hint, 1, 1, 1);
}

int update_exit_requested(void) { return exitNow; }
#else
void update_start(const char *argv0) { (void)argv0; }
int update_frame(void) { return 0; }
void update_draw(void) {}
int update_exit_requested(void) { return 0; }
#endif
