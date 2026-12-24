/*
 * Start-up, storage, buttons and touch screen of the DS port. The pack, the music and the
 * levels are in the ROM's NitroFS; what the player saves goes on the card (fat:/data/pacx).
 */
#include <nds.h>
#include <fat.h>
#include <filesystem.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include "gfx.h"
#include "input.h"
#include "port.h"

/* ================================================================== system */

static int haveCard;

int port_quit_requested(void)
{
    return !pmMainLoop();
}
const char *port_data_dir(void)
{
    return "nitro:";
}

const char *port_language(void)
{
    int lang = PersonalData->language;
    return lang == 3 ? "de" : lang == 2 ? "fr" : "en";
}

int port_storage_dir(char *out, int size)
{
    snprintf(out, size, "fat:/data/pacx");
    if (!haveCard) return 0;
    mkdir("fat:/data", 0777);
    mkdir(out, 0777);
    port_copy_levels("nitro:", out);
    return 1;
}

void port_fatal(const char *message)
{
    consoleDemoInit();
    printf("Pac the Man X\n\n%s\n\nPress START to exit.\n", message);
    while (pmMainLoop()) {
        swiWaitForVBlank();
        scanKeys();
        if (keysDown() & KEY_START) break;
    }
    exit(1);
}

void port_init(void)
{
    defaultExceptionHandler();
    haveCard = fatInitDefault();
    if (!nitroFSInit(NULL)) port_fatal("the files inside the ROM cannot be read");
}

void port_shutdown(void)
{
    soundDisable();
}

/* ================================================================== input */

static u8 held[KEY_COUNT], prev[KEY_COUNT];
static u32 menuHeld, menuPrev, menuPressed, menuRepeat;
static int repeatTimer, anyPressed;
static u32 prevPadBits[2];
static u8 join[2];
static int touching, touchPressed;
static float ptrX, ptrY;
static int shiftHeld;

enum { X_JOIN = 16, X_PAUSE = 32, X_CANCEL = 64 };

void in_init(void) {}

void in_update(void)
{
    scanKeys();
    u32 h = keysHeld();

    memcpy(prev, held, sizeof held);
    memset(held, 0, sizeof held);

    /* player 1: the D-pad; player 2: the face buttons as a diamond (X up, B down, Y left,
       A right); L or R joins, START pauses, SELECT goes back */
    u32 b[2] = {0, 0};
    if (h & KEY_LEFT) b[0] |= 1;
    if (h & KEY_RIGHT) b[0] |= 2;
    if (h & KEY_UP) b[0] |= 4;
    if (h & KEY_DOWN) b[0] |= 8;
    if (h & KEY_Y) b[1] |= 1;
    if (h & KEY_A) b[1] |= 2;
    if (h & KEY_X) b[1] |= 4;
    if (h & KEY_B) b[1] |= 8;
    if (h & (KEY_L | KEY_R)) {
        b[0] |= X_JOIN;
        b[1] |= X_JOIN;
    }
    if (h & KEY_START) b[0] |= X_PAUSE;
    if (h & KEY_SELECT) b[0] |= X_CANCEL;

    for (int p = 0; p < 2; p++) {
        int base = p ? KEY_LEFT2 : KEY_LEFT1;
        for (int d = 0; d < 4; d++)
            if (b[p] & (1u << d)) held[base + d] = 1;
        if (b[p] & X_JOIN) held[KEY_JOIN] = 1;
        join[p] = (b[p] & X_JOIN) != 0;
        if (b[p] & X_PAUSE) held[KEY_PAUSE] = 1;
        if (b[p] & X_CANCEL) held[KEY_CANCEL] = 1;
    }
    shiftHeld = (h & KEY_B) != 0;

    anyPressed = 0;
    for (int i = 0; i < KEY_COUNT; i++)
        if (held[i] && !prev[i]) anyPressed = 1;
    for (int p = 0; p < 2; p++) {
        if (b[p] & ~prevPadBits[p]) anyPressed = 1;
        prevPadBits[p] = b[p];
    }

    u32 m = 0;
    if (h & KEY_UP) m |= MB_UP;
    if (h & KEY_DOWN) m |= MB_DOWN;
    if (h & KEY_LEFT) m |= MB_LEFT;
    if (h & KEY_RIGHT) m |= MB_RIGHT;
    if (h & KEY_A) m |= MB_OK;
    if (h & KEY_B) m |= MB_BACK;
    if (h & KEY_START) m |= MB_PLUS;
    if (h & KEY_SELECT) m |= MB_MINUS;
    if (h & KEY_X) m |= MB_HOME;
    if (h & KEY_Y) m |= MB_1;
    if (h & (KEY_L | KEY_R)) m |= MB_2;

    touchPressed = 0;
    if (h & KEY_TOUCH) {
        touchPosition tp;
        touchRead(&tp);
        if (!touching) touchPressed = 1;
        touching = 1;
        ptrX = tp.px * 2.5f;
        ptrY = tp.py * 2.5f;
        m |= MB_CLICK;
    } else {
        touching = 0;
    }

    menuPrev = menuHeld;
    menuHeld = m;
    menuPressed = m & ~menuPrev;
    menuRepeat = menuPressed;
    u32 dirs = m & (MB_UP | MB_DOWN | MB_LEFT | MB_RIGHT);
    if (dirs && (dirs & menuPrev) == dirs) {
        if (++repeatTimer > 24 && (repeatTimer - 24) % 5 == 0) menuRepeat |= dirs;
    } else {
        repeatTimer = 0;
    }
}

int in_key(int key)
{
    return held[key];
}
int in_join(int player)
{
    return player >= 1 && player <= 2 && join[player - 1];
}
int in_key_pressed(int key)
{
    return held[key] && !prev[key];
}
int in_any_pressed(void)
{
    return anyPressed || (menuPressed & ~MB_CLICK);
}

u32 in_menu_held(void)
{
    return menuHeld;
}
u32 in_menu_pressed(void)
{
    return menuPressed;
}
u32 in_menu_repeat(void)
{
    return menuRepeat;
}

int in_pointer(float *x, float *y)
{
    if (!touching) return 0;
    *x = ptrX;
    *y = ptrY;
    return 1;
}

int in_click(void)
{
    return touchPressed;
}
int in_click_held(void)
{
    return touching;
}
int in_right_click(void)
{
    return 0;
}
int in_shift(void)
{
    return shiftHeld;
}
int in_text(char *ch)
{
    (void)ch;
    return 0;
}
