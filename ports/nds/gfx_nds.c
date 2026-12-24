/*
 * The screens of the DS port. The game's 640x480 view is drawn at 0.4 size, 256x192, by
 * software into one picture that goes to both screens; the touch screen is the bottom one.
 * The pack's pictures are already at 0.4 size (tools/convert_assets.py --nds), while their
 * Tex keeps the original size, which is what the game works in.
 */
#include <nds.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "gfx.h"
#include "pack.h"

#define SW      256
#define SH      192
#define MAX_TEX 160

static u16 fb[SW * SH] ALIGN(32);
static int bgMain;
static int bgSub;
static volatile u32 vblanks;

static Tex textures[MAX_TEX];
static char texnames[MAX_TEX][40];
static int ntex;

int gfx_is_widescreen(void)
{
    return 0;
}
int gfx_is_pal50(void)
{
    return 0;
}
void gfx_restore_state(void) {}
void gfx_set_aspect(int mode)
{
    (void)mode;
}
float gfx_screen_to_view_x(float x)
{
    return x;
}

static void on_vblank(void)
{
    vblanks++;
}

void gfx_init(void)
{
    videoSetMode(MODE_5_2D);
    videoSetModeSub(MODE_5_2D);
    vramSetBankA(VRAM_A_MAIN_BG);
    vramSetBankC(VRAM_C_SUB_BG);
    bgMain = bgInit(3, BgType_Bmp16, BgSize_B16_256x256, 0, 0);
    bgSub = bgInitSub(3, BgType_Bmp16, BgSize_B16_256x256, 0, 0);
    irqSet(IRQ_VBLANK, on_vblank);
    irqEnable(IRQ_VBLANK);
}

int gfx_frame_steps(void)
{
    static u32 last;
    u32 now = vblanks, n = now - last;
    last = now;
    return n < 1 ? 1 : n > 4 ? 4 : (int)n;
}

/* Tex.obj is the pixels, pw and ph the size they are stored at */
Tex *gfx_tex(const char *name)
{
    for (int i = 0; i < ntex; i++)
        if (strcmp(texnames[i], name) == 0) return &textures[i];
    const PackEntry *e = pack_find(name);
    if (!e || e->type != PK_TEX || ntex >= MAX_TEX) return NULL;
    Tex *t = &textures[ntex];
    strncpy(texnames[ntex], name, 39);
    ntex++;
    t->w = e->w;
    t->h = e->h;
    t->pw = e->pw;
    t->ph = e->ph;
    t->fmt = e->fmt;
    t->mem = NULL;
    t->obj = (void *)pack_data(e);
    return t;
}

Tex *gfx_tex_rgba(const u8 *rgba, int w, int h)
{
    Tex *t = calloc(1, sizeof(Tex));
    if (!t) return NULL;
    int pw = w * 2 / 5, ph = h * 2 / 5;
    if (pw < 1) pw = 1;
    if (ph < 1) ph = 1;
    u16 *px = malloc(pw * ph * 2);
    if (!px) {
        free(t);
        return NULL;
    }
    for (int y = 0; y < ph; y++)
        for (int x = 0; x < pw; x++) {
            const u8 *p = rgba + ((y * h / ph) * w + x * w / pw) * 4;
            px[y * pw + x] = p[3] < 110 ? 0 : BIT(15) | RGB15(p[0] >> 3, p[1] >> 3, p[2] >> 3);
        }
    t->w = w;
    t->h = h;
    t->pw = pw;
    t->ph = ph;
    t->fmt = PK_RGBA8;
    t->obj = t->mem = px;
    return t;
}

static int redrawAll = 1;

void gfx_tex_free(Tex *t)
{
    if (!t || !t->mem) return; /* pack pictures stay */
    redrawAll = 1;             /* a new picture may get the same memory */
    free(t->mem);
    free(t);
}

/*
 * The maze is some 1300 small pictures that hardly ever change, far too many to draw 60
 * times a second. So a frame is first only recorded; gfx_end compares it with the frame
 * before and repaints just the 16x16 cells where something differs.
 */
#define MAX_CMDS 2048
#define CELL     16
#define COLS     (SW / CELL)
#define ROWS     (SH / CELL)

typedef struct {
    const Tex *t; /* NULL: a plain rectangle */
    float qx, qy, qw, qh, x, y, w, h, angle, r, g, b, a;
    int flip;
} Key;
typedef struct {
    Key k;
    s16 x0, y0, x1, y1;
    u8 matched;
} Cmd;

static Cmd bufs[2][MAX_CMDS];
static int counts[2], cur;
static u16 dirty[ROWS];
static int clipX0, clipY0, clipX1, clipY1;

static u16 under[SW * SH] ALIGN(32); /* the kept background and maze */
static u16 *target = fb;             /* where the draw functions write */
static int building, underUsed, underWas, underValid;
static u32 underHash;

void gfx_begin(void)
{
    counts[cur] = 0;
    underWas = underUsed;
    underUsed = 0;
}

static void draw_rect(const Key *k);
static void draw_quad(const Key *k);

int gfx_static_begin(u32 hash)
{
    counts[cur] = 0; /* the picture covers whatever came before */
    underUsed = 1;
    if (underValid && hash == underHash) return 0;
    underHash = hash;
    building = 1;
    target = under;
    for (int i = 0; i < SW * SH; i++)
        under[i] = BIT(15);
    clipX0 = clipY0 = 0;
    clipX1 = SW;
    clipY1 = SH;
    return 1;
}

void gfx_static_end(void)
{
    building = 0;
    target = fb;
    underValid = 1;
    redrawAll = 1;
}

static void mark(const Cmd *c)
{
    int x0 = c->x0 < 0 ? 0 : c->x0, y0 = c->y0 < 0 ? 0 : c->y0;
    int x1 = c->x1 > SW ? SW : c->x1, y1 = c->y1 > SH ? SH : c->y1;
    if (x0 >= x1 || y0 >= y1) return;
    u16 bits = (u16)(((1u << ((x1 - 1) / CELL + 1)) - 1) & ~((1u << (x0 / CELL)) - 1));
    for (int r = y0 / CELL; r <= (y1 - 1) / CELL; r++)
        dirty[r] |= bits;
}

static void compare(void)
{
    Cmd *now = bufs[cur], *old = bufs[cur ^ 1];
    const int n = counts[cur], m = counts[cur ^ 1];
    for (int j = 0; j < m; j++)
        old[j].matched = 0;
    int j = 0;
    for (int i = 0; i < n; i++) {
        /* usually the same place in the list; a sprite that came or went shifts it a little */
        int found = -1;
        if (j < m && !old[j].matched && !memcmp(&now[i].k, &old[j].k, sizeof(Key))) {
            found = j;
        } else {
            for (int o = j - 8 < 0 ? 0 : j - 8; o < m && o < j + 24; o++)
                if (!old[o].matched && !memcmp(&now[i].k, &old[o].k, sizeof(Key))) {
                    found = o;
                    break;
                }
        }
        if (found >= 0) {
            old[found].matched = 1;
            now[i].x0 = old[found].x0;
            now[i].y0 = old[found].y0;
            now[i].x1 = old[found].x1;
            now[i].y1 = old[found].y1;
            j = found + 1;
        } else {
            mark(&now[i]);
            j++;
        }
    }
    for (int o = 0; o < m; o++)
        if (!old[o].matched) mark(&old[o]);
}

static void repaint(void)
{
    const Cmd *now = bufs[cur];
    for (int r = 0; r < ROWS; r++) {
        int c = 0;
        while (c < COLS) {
            if (!(dirty[r] & (1u << c))) {
                c++;
                continue;
            }
            int e = c;
            while (e < COLS && (dirty[r] & (1u << e)))
                e++;
            /* the same run in the rows below goes with it */
            const u16 bits = (u16)(((1u << e) - 1) & ~((1u << c) - 1));
            int b = r + 1;
            while (b < ROWS && (dirty[b] & bits) == bits)
                dirty[b++] &= ~bits;
            clipX0 = c * CELL;
            clipX1 = e * CELL;
            clipY0 = r * CELL;
            clipY1 = b * CELL;
            if (underUsed)
                for (int y = clipY0; y < clipY1; y++)
                    memcpy(fb + y * SW + clipX0, under + y * SW + clipX0, (clipX1 - clipX0) * 2);
            for (int i = 0; i < counts[cur]; i++) {
                const Cmd *d = &now[i];
                if (d->x1 <= clipX0 || d->x0 >= clipX1 || d->y1 <= clipY0 || d->y0 >= clipY1) continue;
                if (d->k.t)
                    draw_quad(&d->k);
                else
                    draw_rect(&d->k);
            }
            c = e;
        }
    }
}

void gfx_end(void)
{
    if (underUsed != underWas) redrawAll = 1;
    if (redrawAll) counts[cur ^ 1] = 0;
    memset(dirty, 0, sizeof dirty);
    compare();
    if (redrawAll) memset(dirty, 0xff, sizeof dirty);
    redrawAll = 0;
    repaint();
    cur ^= 1;
    DC_FlushRange(fb, sizeof fb);
    swiWaitForVBlank();
    dmaCopyWords(3, fb, bgGetGfxPtr(bgMain), sizeof fb);
    dmaCopyWords(3, fb, bgGetGfxPtr(bgSub), sizeof fb);
}

static inline int scr(float v)
{
    return (int)floorf(v * 0.4f + 0.5f);
}

static inline int unit(float v)
{
    return v <= 0 ? 0 : v >= 1 ? 32 : (int)(v * 32.0f + 0.5f);
}

/* src tinted by (r, g, b)/32 over dst with coverage a/32 */
static inline u16 shade(u16 src, u16 dst, int r, int g, int b, int a)
{
    int sr = ((src & 31) * r) >> 5, sg = (((src >> 5) & 31) * g) >> 5, sb = (((src >> 10) & 31) * b) >> 5;
    if (a < 32) {
        int dr = dst & 31, dg = (dst >> 5) & 31, db = (dst >> 10) & 31;
        sr = dr + (((sr - dr) * a) >> 5);
        sg = dg + (((sg - dg) * a) >> 5);
        sb = db + (((sb - db) * a) >> 5);
    }
    return (u16)(BIT(15) | sr | (sg << 5) | (sb << 10));
}

/* bbox of a command; a thin line stays visible */
static void record(const Tex *t, float qx, float qy, float qw, float qh, float x, float y, float w, float h,
                   float angle, int flip, float r, float g, float b, float a)
{
    if (a <= 0.001f || w <= 0 || h <= 0) return;
    if (building) {
        const Key k = {t, qx, qy, qw, qh, x, y, w, h, angle, r, g, b, a, flip};
        if (t)
            draw_quad(&k);
        else
            draw_rect(&k);
        return;
    }
    if (counts[cur] >= MAX_CMDS) return;
    Cmd *c = &bufs[cur][counts[cur]++];
    c->k = (Key){t, qx, qy, qw, qh, x, y, w, h, angle, r, g, b, a, flip};
    /* the same command as last time keeps its box (see compare); only new ones need it */
    const Cmd *o = counts[cur] - 1 < counts[cur ^ 1] ? &bufs[cur ^ 1][counts[cur] - 1] : NULL;
    if (o && !memcmp(&o->k, &c->k, sizeof(Key))) {
        c->x0 = o->x0;
        c->y0 = o->y0;
        c->x1 = o->x1;
        c->y1 = o->y1;
        return;
    }
    int x0 = scr(x), x1 = scr(x + w), y0 = scr(y), y1 = scr(y + h);
    if (x1 == x0) x1++;
    if (y1 == y0) y1++;
    if (angle > 0.01f || angle < -0.01f) { /* the box around the turned picture */
        int grow = (x1 - x0 > y1 - y0 ? x1 - x0 : y1 - y0) / 4 + 1;
        x0 -= grow;
        y0 -= grow;
        x1 += grow;
        y1 += grow;
    }
    c->x0 = x0;
    c->y0 = y0;
    c->x1 = x1;
    c->y1 = y1;
}

void gfx_rect(float x, float y, float w, float h, float r, float g, float b, float a)
{
    record(NULL, 0, 0, 0, 0, x, y, w, h, 0, 0, r, g, b, a);
}

void gfx_quad(const Tex *t, float qx, float qy, float qw, float qh, float x, float y, float w, float h, float angle,
              int flip, float r, float g, float b, float a)
{
    if (!t || !t->obj) return;
    record(t, qx, qy, qw, qh, x, y, w, h, angle, flip, r, g, b, a);
}

static void draw_rect(const Key *k)
{
    int x0 = scr(k->x), x1 = scr(k->x + k->w), y0 = scr(k->y), y1 = scr(k->y + k->h);
    int ca = unit(k->a);
    if (ca <= 0) return;
    if (x1 == x0) x1++;
    if (y1 == y0) y1++;
    if (x0 < clipX0) x0 = clipX0;
    if (y0 < clipY0) y0 = clipY0;
    if (x1 > clipX1) x1 = clipX1;
    if (y1 > clipY1) y1 = clipY1;
    if (x0 >= x1 || y0 >= y1) return;
    u16 c = (u16)(BIT(15) | (unit(k->r) * 31 / 32) | ((unit(k->g) * 31 / 32) << 5) | ((unit(k->b) * 31 / 32) << 10));
    for (int j = y0; j < y1; j++) {
        u16 *d = target + j * SW;
        if (ca >= 32)
            for (int i = x0; i < x1; i++)
                d[i] = c;
        else
            for (int i = x0; i < x1; i++)
                d[i] = shade(c, d[i], 32, 32, 32, ca);
    }
}

void gfx_frame(float x, float y, float w, float h, float t, float r, float g, float b, float a)
{
    gfx_rect(x, y, w, t, r, g, b, a);
    gfx_rect(x, y + h - t, w, t, r, g, b, a);
    gfx_rect(x, y + t, t, h - 2 * t, r, g, b, a);
    gfx_rect(x + w - t, y + t, t, h - 2 * t, r, g, b, a);
}

__attribute__((target("arm"), optimize("O3"))) static void draw_quad(const Key *k)
{
    const Tex *t = k->t;
    const float qx = k->qx, qy = k->qy, qw = k->qw, qh = k->qh, x = k->x, y = k->y, w = k->w, h = k->h;
    const float angle = k->angle, r = k->r, g = k->g, b = k->b, a = k->a;
    const int flip = k->flip;
    const u16 *tex = t->obj;
    const int tw = t->pw, th = t->ph;
    const float kx = (float)t->pw / t->w, ky = (float)t->ph / t->h;
    const int cr = unit(r), cg = unit(g), cb = unit(b), ca = unit(a);
    const int plain = cr == 32 && cg == 32 && cb == 32 && ca == 32;

    /* the piece of the stored picture, in 16.16 */
    int u0 = (int)(qx * kx * 65536.0f), v0 = (int)(qy * ky * 65536.0f);
    int uw = (int)(qw * kx * 65536.0f), vh = (int)(qh * ky * 65536.0f);
    int x0 = scr(x), x1 = scr(x + w), y0 = scr(y), y1 = scr(y + h);
    if (x1 == x0) x1++;
    if (y1 == y0) y1++;
    const int dw = x1 - x0, dh = y1 - y0;
    if (dw <= 0 || dh <= 0) return;

    if (kx > 0.6f) {
        /* a picture kept at twice the screen's size (the letters): four samples a pixel */
        const int du = uw / dw, dv = vh / dh;
        int i0 = x0 < clipX0 ? clipX0 - x0 : 0, i1 = x1 > clipX1 ? clipX1 - x0 : dw;
        int j0 = y0 < clipY0 ? clipY0 - y0 : 0, j1 = y1 > clipY1 ? clipY1 - y0 : dh;
        for (int j = j0; j < j1; j++) {
            u16 *d = target + (y0 + j) * SW + x0;
            for (int i = i0; i < i1; i++) {
                int n = 0, sr = 0, sg = 0, sb = 0;
                for (int s = 0; s < 4; s++) {
                    int tx = (u0 + du * i + du / 4 + (s & 1) * du / 2) >> 16;
                    int ty = (v0 + dv * j + dv / 4 + (s >> 1) * dv / 2) >> 16;
                    if (tx < 0 || ty < 0 || tx >= tw || ty >= th) continue;
                    u16 p = tex[ty * tw + tx];
                    if (!(p & BIT(15))) continue;
                    n++;
                    sr += p & 31;
                    sg += (p >> 5) & 31;
                    sb += (p >> 10) & 31;
                }
                if (!n) continue;
                u16 p = (u16)(BIT(15) | (sr / n) | ((sg / n) << 5) | ((sb / n) << 10));
                int cover = n >= 3 ? 32 : n * 12; /* thin strokes count for more */
                d[i] = shade(p, d[i], cr, cg, cb, (cover * ca) >> 5);
            }
        }
        return;
    }

    if (angle < 0.01f && angle > -0.01f) {
        const int du = uw / dw, dv = vh / dh;
        int i0 = x0 < clipX0 ? clipX0 - x0 : 0, i1 = x1 > clipX1 ? clipX1 - x0 : dw;
        int j0 = y0 < clipY0 ? clipY0 - y0 : 0, j1 = y1 > clipY1 ? clipY1 - y0 : dh;
        for (int j = j0; j < j1; j++) {
            int ty = (v0 + dv * j + dv / 2) >> 16;
            if (ty < 0 || ty >= th) continue;
            const u16 *s = tex + ty * tw;
            u16 *d = target + (y0 + j) * SW + x0;
            int u = flip ? u0 + uw - du / 2 - 1 - du * i0 : u0 + du / 2 + du * i0;
            const int step = flip ? -du : du;
            for (int i = i0; i < i1; i++, u += step) {
                int tx = u >> 16;
                if (tx < 0 || tx >= tw) continue;
                u16 p = s[tx];
                if (!(p & BIT(15))) continue;
                d[i] = plain ? p : shade(p, d[i], cr, cg, cb, ca);
            }
        }
        return;
    }

    /* turned about its centre, clockwise on screen: walk the box around it backwards */
    const float rad = angle * (float)M_PI / 180.0f, co = cosf(rad), si = sinf(rad);
    const float cx = x0 + dw * 0.5f, cy = y0 + dh * 0.5f;
    const float ex = (fabsf(co) * dw + fabsf(si) * dh) * 0.5f, ey = (fabsf(si) * dw + fabsf(co) * dh) * 0.5f;
    int bx0 = (int)floorf(cx - ex), bx1 = (int)ceilf(cx + ex);
    int by0 = (int)floorf(cy - ey), by1 = (int)ceilf(cy + ey);
    if (bx0 < clipX0) bx0 = clipX0;
    if (by0 < clipY0) by0 = clipY0;
    if (bx1 > clipX1) bx1 = clipX1;
    if (by1 > clipY1) by1 = clipY1;
    for (int j = by0; j < by1; j++) {
        for (int i = bx0; i < bx1; i++) {
            float px = i + 0.5f - cx, py = j + 0.5f - cy;
            float lx = px * co + py * si + dw * 0.5f, ly = -px * si + py * co + dh * 0.5f;
            if (lx < 0 || ly < 0 || lx >= dw || ly >= dh) continue;
            if (flip) lx = dw - lx;
            int tx = (u0 + (int)(lx / dw * uw)) >> 16, ty = (v0 + (int)(ly / dh * vh)) >> 16;
            if (tx < 0 || ty < 0 || tx >= tw || ty >= th) continue;
            u16 p = tex[ty * tw + tx];
            if (!(p & BIT(15))) continue;
            target[j * SW + i] = plain ? p : shade(p, target[j * SW + i], cr, cg, cb, ca);
        }
    }
}

void gfx_cursor(float x, float y)
{
    (void)x;
    (void)y;
} /* the stylus is the pointer */

/* the last finished frame, for the test build */
int gfx_grab(u8 *rgb, int w, int h)
{
    if (w != SW || h != SH) return 0;
    for (int i = 0; i < SW * SH; i++) {
        u16 p = fb[i];
        rgb[i * 3] = (p & 31) << 3;
        rgb[i * 3 + 1] = ((p >> 5) & 31) << 3;
        rgb[i * 3 + 2] = ((p >> 10) & 31) << 3;
    }
    return 1;
}
