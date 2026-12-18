/* The update box of the console's libXupdate, drawn with the game's own panel and fonts. */
#include "update.h"
#ifndef PACX_TEST
#include <stdio.h>
#include "gfx.h"
#include "input.h"
#include "ui.h"

#define APP_VERSION "1.1.1"
#define OWNER       "quatric"
#define REPO        "PactheManX"

/* Crash reports go here, only if the user presses A after a crash */
#define CRASH_DSN   "https://4af8d0f82b0178ec8750b82e8f4f994e@o107347.ingest.us.sentry.io/4512624664444928"

#if defined(PACX_PORT) && defined(PACX_3DS)
#include <3dsupdate.h>
typedef ctrupdate_popup Popup;
#define A_BIT 1 /* KEY_A / KEY_B */
#define B_BIT 2
#define START()                                                                                                        \
    (CTRUPDATE_SetAppPath(argv0), CTRUPDATE_CrashInit("PactheManX", APP_VERSION, CRASH_DSN, NULL),                     \
     CTRUPDATE_Start(OWNER, REPO, APP_VERSION))
#define POPUP  CTRUPDATE_Popup
#define P_OPEN CTRUPDATE_POPUP_OPEN
#define P_EXIT CTRUPDATE_POPUP_EXIT
#elif defined(PACX_PORT) && defined(__WIIU__)
#include <wiiuupdate.h>
typedef wiiuupdate_popup Popup;
#define A_BIT 0x8000 /* VPAD_BUTTON_A / _B */
#define B_BIT 0x4000
#define START()                                                                                                        \
    (WIIUUPDATE_SetAppPath(argv0), WIIUUPDATE_CrashInit("PactheManX", APP_VERSION, CRASH_DSN, NULL),                   \
     WIIUUPDATE_Start(OWNER, REPO, APP_VERSION))
#define POPUP  WIIUUPDATE_Popup
#define P_OPEN WIIUUPDATE_POPUP_OPEN
#define P_EXIT WIIUUPDATE_POPUP_EXIT
#elif defined(PACX_PORT) && defined(__SWITCH__)
#include <nxupdate.h>
typedef nxupdate_popup Popup;
#define A_BIT   1 /* HidNpadButton_A / _B */
#define B_BIT   2
#define START() (NXUPDATE_SetAppPath(argv0), NXUPDATE_Start(OWNER, REPO, APP_VERSION))
#define POPUP   NXUPDATE_Popup
#define P_OPEN  NXUPDATE_POPUP_OPEN
#define P_EXIT  NXUPDATE_POPUP_EXIT
#elif !defined(PACX_PORT)
#include <wiiupdate.h>
typedef wiiupdate_popup Popup;
#define A_BIT 0x0008 /* WPAD_BUTTON_A / _B */
#define B_BIT 0x0004
#define START()                                                                                                        \
    (WIIUPDATE_SetAppPath(argv0), WIIUPDATE_CrashInit("PactheManX", APP_VERSION, CRASH_DSN, NULL),                     \
     WIIUPDATE_Start(OWNER, REPO, APP_VERSION))
#define POPUP  WIIUPDATE_Popup
#define P_OPEN WIIUPDATE_POPUP_OPEN
#define P_EXIT WIIUPDATE_POPUP_EXIT
#else
#define NO_UPDATER /* the desktop (SDL) builds update through their own package */
#endif

#ifndef NO_UPDATER
static Popup pop;
static int open, exitNow;

void update_start(const char *argv0)
{
    START();
}

int update_frame(void)
{
    const u32 m = in_menu_pressed();
    const int st = POPUP(((m & MB_OK) ? A_BIT : 0) | ((m & MB_BACK) ? B_BIT : 0), &pop);
    open = st == P_OPEN;
    if (st == P_EXIT) exitNow = 1;
    return open;
}

void update_draw(void)
{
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

int update_exit_requested(void)
{
    return exitNow;
}
#endif
#endif
#if defined(PACX_TEST) || defined(NO_UPDATER)
void update_start(const char *argv0)
{
    (void)argv0;
}
int update_frame(void)
{
    return 0;
}
void update_draw(void) {}
int update_exit_requested(void)
{
    return 0;
}
#endif
