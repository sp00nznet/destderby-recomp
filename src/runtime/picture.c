/*
 * picture.c - the settings that change the game's picture: more pixels, more view, more pictures.
 *
 * The game draws everything into a 320x200 buffer of its own (0x77C96C) with a handful of routines:
 * flat and textured triangles, filled, copied and stretched rectangles, and the ground, a line of
 * the floor at a time. Each is taken over here: the game's own runs as ever, then, when the player
 * asked for more, the same shape is drawn again into a second buffer, 2 to 4 times as fine and, with
 * widescreen, wider on both sides. The textures, the colors and the blending are the game's.
 *
 * The game rounds its corners to whole pixels before it draws. The projection is taken over too, to
 * keep the part it drops, by the rounded corner it belongs to: shapes that shared a corner still do.
 *
 * Smooth motion: the game simulates a step every third tick of its 70 Hz timer, and its race loop
 * already moves what it draws on by thirds of a step (0x47DCFB), by when it gets to draw. dd_draw
 * draws again at the two ticks between steps, that way, and puts the game's memory back after each:
 * the simulation never sees it.
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>

#include "recomp_types.h"
#include "dos32.h"
#include "picture.h"

extern const uint32_t recomp_image_base, recomp_image_size;
extern void (*recomp_yield_hook)(void);

#define G8(va) (*(uint8_t*)dos32_mem(va))
#define G16(va) (*(int16_t*)dos32_mem(va))
#define G32(va) (*(int32_t*)dos32_mem(va))
#define BUFFER 0x77C96C                   /* the game's 320x200 picture */
#define BLEND(tex, under) G8(0x5647EC + (uint32_t)(tex) * 256 + (under))
#define SHADE(tex) G8(0x5747EC + (tex))
#define SIN(a) G16(0x479078 + 2 * ((a) & 0xFFF))      /* 4096 is 1 */
#define COS(a) G16(0x479878 + 2 * ((a) & 0xFFF))

picture_settings g_picture = { 1, 0, 0 };

static uint8_t hi[PICTURE_MAX_W * PICTURE_MAX_H];
static int S = 1, M, W = 320, H = 200;    /* the scale, the margin on each side in the game's pixels, the buffer's size */
static int on;                            /* the second buffer is being drawn */
static int in_sky, scene, paused, was_paused;         /* scene: a race's view was drawn since the last picture went out */
double picture_ms;                        /* drawing, since `fps` last asked */
int picture_between;                      /* drawing between two steps: what it does is taken back */

/* ---- the corners' fractions ------------------------------------------------- */

#define SLOTS 16384
static struct { uint32_t key, gen; float x, y; } corner[SLOTS];
static uint32_t gen = 1;
static uint32_t slot(uint32_t key) { return (key * 2654435761u) >> 18; }
static void corner_put(int x, int y, double fx, double fy) {
    if (fabs(fx - x - .5) > 1.5 || fabs(fy - y - .5) > 1.5) return;    /* not the same point: the game clamped it */
    uint32_t key = (uint16_t)x | (uint32_t)(uint16_t)y << 16, i = slot(key);
    for (int k = 0; k < 64; k++, i = (i + 1) & (SLOTS - 1))
        if (corner[i].gen != gen || corner[i].key == key) {
            corner[i].key = key; corner[i].gen = gen; corner[i].x = (float)fx; corner[i].y = (float)fy;
            return;
        }
}
static void corner_get(int x, int y, double* fx, double* fy) {
    uint32_t key = (uint16_t)x | (uint32_t)(uint16_t)y << 16, i = slot(key);
    *fx = x; *fy = y;
    if (g_picture.check) return;
    for (int k = 0; k < 64 && corner[i].gen == gen; k++, i = (i + 1) & (SLOTS - 1))
        if (corner[i].key == key) { *fx = corner[i].x; *fy = corner[i].y; return; }
}

/* The game's projection (0x40EB28, 0x413653): v through the matrix at [0x47903E] and the place at [0x479042]. */
static void project(uint32_t v, uint32_t out) {
    uint32_t m = (uint32_t)G32(0x47903E), t = (uint32_t)G32(0x479042);
    double p[3], f = G16(0x5647E4);
    for (int k = 0; k < 3; k++)
        p[k] = (G16(m + 6 * k) * (double)G16(v) + G16(m + 6 * k + 2) * (double)G16(v + 2) + G16(m + 6 * k + 4) * (double)G16(v + 4)) / 4096 + G32(t + 4 * k);
    if (p[2] <= f / 2) return;
    corner_put(G16(out), G16(out + 2), p[0] * f / p[2] + G16(0x5647E2), p[1] * f / p[2] * f / 512 + G16(0x5647E0));
}
void dd_project_model(void (*lifted)(void)) {
    uint32_t v = (uint32_t)G32(g_esp + 8), out = (uint32_t)G32(0x473348);
    int n = G32(g_esp + 12);
    lifted();
    if (on) for (int i = 0; i < n; i++) project(v + 8 * i, out + 8 * i);
}
void dd_project_one(void (*lifted)(void)) {
    uint32_t v = g_esi, out = (uint32_t)G32(0x479056);
    lifted();
    if (on) project(v, out);
}

/* ---- the shapes ------------------------------------------------------------- */

static int floori(double v) { return (int)floor(v); }
static int ceili(double v) { return (int)ceil(v); }
static int clampi(int v, int lo, int hi_) { return v < lo ? lo : v > hi_ ? hi_ : v; }

/* The edge from a to b at line y, the same whichever triangle asks. */
typedef struct { double x, y; } pt;
static double edge(pt a, pt b, double y) {
    if (a.y > b.y || (a.y == b.y && a.x > b.x)) { pt t = a; a = b; b = t; }
    return a.x + (y - a.y) * (b.x - a.x) / (b.y - a.y);
}

/* u and v NULL: flat, in color. */
static void triangle(const int* x, const int* y, const int* u, const int* v, uint8_t color) {
    int lx = x[0], hx = x[0], ly = y[0], hy = y[0];
    for (int k = 1; k < 3; k++) {
        if (x[k] < lx) lx = x[k]; if (x[k] > hx) hx = x[k];
        if (y[k] < ly) ly = y[k]; if (y[k] > hy) hy = y[k];
    }
    /* The game leaves out what is 512 pixels long or more, and so do we. */
    if (hx - lx >= 512 || hy - ly >= 512 || hx < -M || lx >= 320 + M || hy < 0 || ly >= 200) return;
    pt p[3];
    for (int k = 0; k < 3; k++) {
        corner_get(x[k], y[k], &p[k].x, &p[k].y);
        p[k].x = (p[k].x + M) * S; p[k].y *= S;
    }
    double area = (p[1].x - p[0].x) * (p[2].y - p[0].y) - (p[2].x - p[0].x) * (p[1].y - p[0].y);
    if (area == 0) return;
    double ux = 0, uy = 0, vx = 0, vy = 0;
    if (u) {
        double du1 = u[1] - u[0], du2 = u[2] - u[0], dv1 = v[1] - v[0], dv2 = v[2] - v[0];
        ux = (du1 * (p[2].y - p[0].y) - du2 * (p[1].y - p[0].y)) / area;
        uy = (du2 * (p[1].x - p[0].x) - du1 * (p[2].x - p[0].x)) / area;
        vx = (dv1 * (p[2].y - p[0].y) - dv2 * (p[1].y - p[0].y)) / area;
        vy = (dv2 * (p[1].x - p[0].x) - dv1 * (p[2].x - p[0].x)) / area;
    }
    int umin = 0, umax = 0, vmin = 0, vmax = 0;
    if (u) {
        umin = umax = u[0]; vmin = vmax = v[0];
        for (int k = 1; k < 3; k++) {
            if (u[k] < umin) umin = u[k]; if (u[k] > umax) umax = u[k];
            if (v[k] < vmin) vmin = v[k]; if (v[k] > vmax) vmax = v[k];
        }
    }
    double top = fmin(p[0].y, fmin(p[1].y, p[2].y)), bottom = fmax(p[0].y, fmax(p[1].y, p[2].y));
    int y0 = clampi(ceili(top), 0, H), y1 = clampi(ceili(bottom), 0, H);
    for (int Y = y0; Y < y1; Y++) {
        double a = 1e9, b = -1e9;
        for (int k = 0; k < 3; k++) {
            pt q = p[k], r = p[(k + 1) % 3];
            if (q.y == r.y || Y < fmin(q.y, r.y) || Y > fmax(q.y, r.y)) continue;
            double e = edge(q, r, Y);
            if (e < a) a = e;
            if (e > b) b = e;
        }
        int x0 = floori(a), x1 = floori(b);
        if (x0 < 0) x0 = 0;
        if (x1 > W) x1 = W;
        if (x0 >= x1) continue;
        uint8_t* d = hi + (size_t)Y * W;
        if (!u) { memset(d + x0, color, (size_t)(x1 - x0)); continue; }
        /* The left edge's own place is where the game starts the texture. */
        double left = a > x0 ? a - x0 : 0;
        double U = u[0] + (x0 + left - p[0].x) * ux + (Y - p[0].y) * uy, V = v[0] + (x0 + left - p[0].x) * vx + (Y - p[0].y) * vy;
        int64_t fu = (int64_t)(U * 65536), fv = (int64_t)(V * 65536), su = (int64_t)(ux * 65536), sv = (int64_t)(vx * 65536);
        const uint8_t* tex = dos32_mem(0x57C96C);
        int64_t lu = fu + su * (x1 - x0 - 1), lv = fv + sv * (x1 - x0 - 1);
        if (fmin(fu, lu) >= umin * 65536. && fmax(fu, lu) < (umax + 1) * 65536. && fmin(fv, lv) >= vmin * 65536. && fmax(fv, lv) < (vmax + 1) * 65536.) {
            uint32_t iu = (uint32_t)fu, iv = (uint32_t)fv, du = (uint32_t)su, dv = (uint32_t)sv;      /* the whole line within the texture */
            for (int X = x0; X < x1; X++, iu += du, iv += dv) d[X] = tex[(iv >> 16) * 256 + (iu >> 16 & 255)];
        } else for (int X = x0; X < x1; X++, fu += su, fv += sv) {
            int tu = clampi((int)(fu >> 16), umin, umax), tv = clampi((int)(fv >> 16), vmin, vmax);
            d[X] = tex[(uint32_t)tv * 256 + (tu & 255)];
        }
    }
}

/* The triangle's corners: given (0x4785F8, 0x478604), or by number in the table the model was projected to. */
static void tri(int numbered, int textured) {
    int x[3], y[3], u[3], v[3];
    for (int k = 0; k < 3; k++) {
        if (numbered) {
            uint32_t c = 0x4818D4 + 8 * (uint16_t)G16(g_esi + 2 * k);
            x[k] = G16(c); y[k] = G16(c + 2);
        } else { x[k] = G32(0x4785F8 + 4 * k); y[k] = G32(0x478604 + 4 * k); }
        int t = 4 * (k ? 3 - k : 0);      /* the texture's are kept first, third, second */
        if (textured) { u[k] = G32(0x4785B4 + t); v[k] = G32(0x4785EC + t); }
    }
    triangle(x, y, textured ? u : NULL, textured ? v : NULL, G8(0x4784E0));
}
void dd_flat(void (*lifted)(void))        { if (on) tri(0, 0); lifted(); }
void dd_flat_model(void (*lifted)(void))  { if (on) tri(1, 0); lifted(); }
void dd_tex(void (*lifted)(void))         { if (on) tri(0, 1); lifted(); }
void dd_tex_model(void (*lifted)(void))   { if (on) tri(1, 1); lifted(); }

/* A rectangle of the game's screen, x0..x1 and y0..y1, in the second buffer, one that spans the screen
 * spans the margins too. */
typedef struct { int x0, y0, x1, y1; } box;
static box place(int x0, int y0, int x1, int y1) {
    box b = { (x0 + M) * S, y0 * S, (x1 + M) * S, y1 * S };
    if (x0 <= 0 && x1 >= 320) { b.x0 = 0; b.x1 = W; }
    b.x0 = clampi(b.x0, 0, W); b.x1 = clampi(b.x1, 0, W);
    b.y0 = clampi(b.y0, 0, H); b.y1 = clampi(b.y1, 0, H);
    return b;
}

void dd_rect(void (*lifted)(void)) {
    uint32_t c = g_ebx;
    if (on) {
        box b = place(G16(c + 8), G16(c + 10), G16(c + 8) + G16(c + 12), G16(c + 10) + G16(c + 14));
        for (int Y = b.y0; Y < b.y1; Y++) memset(hi + (size_t)Y * W + b.x0, G8(c + 6), (size_t)(b.x1 > b.x0 ? b.x1 - b.x0 : 0));
    }
    lifted();
}

/* A copied (sw, sh the same as w, h) or stretched picture. mode: 0 with holes, 1 blended, 2 plain, 3 shaded with holes. */
static void sprite(int x, int y, int w, int h, int u, int v, int sw, int sh, int mode) {
    if (w <= 0 || h <= 0) return;
    box b = place(x, y, x + w, y + h), clip = place(G16(0x5647D8), G16(0x5647E6), G16(0x5647DA), G16(0x5647E8));
    int X0 = (x + M) * S, Y0 = y * S;
    if (x <= 0 && x + w >= 320) { b.x0 = clampi(X0, 0, W); b.x1 = clampi((x + w + M) * S, 0, W); }     /* a picture isn't stretched */
    if (b.x0 < clip.x0) b.x0 = clip.x0; if (b.x1 > clip.x1) b.x1 = clip.x1;
    if (b.y0 < clip.y0) b.y0 = clip.y0; if (b.y1 > clip.y1) b.y1 = clip.y1;
    uint32_t su = ((uint32_t)sw << 16) / (uint32_t)w, sv = ((uint32_t)sh << 16) / (uint32_t)h;
    uint64_t step = (((uint64_t)su << 16) + S - 1) / S;       /* rounded up: a whole pixel starts on its texel */
    for (int Y = b.y0; Y < b.y1; Y++) {
        uint8_t* d = hi + (size_t)Y * W;
        uint64_t at = (uint64_t)(b.x0 - X0) * step;
        const uint8_t *row = dos32_mem(0x57C96C + (uint32_t)(v + (int)((uint64_t)(Y - Y0) * sv / S >> 16)) * 256 + u);
        for (int X = b.x0; X < b.x1; X++, at += step) {
            uint8_t t = row[at >> 32];
            if (mode == 1) d[X] = BLEND(t, d[X]);
            else if (mode == 2) d[X] = t;
            else if (t) d[X] = mode == 3 ? SHADE(t) : t;
        }
    }
}
void dd_copy(void (*lifted)(void)) {
    uint32_t c = g_ebx;
    if (on) {
        int8_t m = (int8_t)G8(c + 6);
        int x = G16(c + 8), y = G16(c + 10), u = (uint16_t)G16(c + 12), v = (uint16_t)G16(c + 14), w = (uint16_t)G16(c + 16), h = (uint16_t)G16(c + 18);
        int mode = m == 1 ? 1 : m < 1 ? 0 : m == 3 ? 3 : 2;
        sprite(x, y, w, h, u, v, w, h, mode);
        if (in_sky && M) {                /* the sky goes round in 320 pixels */
            G16(0x5647D8) = 0; G16(0x5647DA) = 320;
            sprite(x - 320, y, w, h, u, v, w, h, mode);
            sprite(x + 320, y, w, h, u, v, w, h, mode);
        }
    }
    lifted();
}
void dd_stretch(void (*lifted)(void)) {
    uint32_t c = g_ebx;
    if (on) {
        int8_t m = (int8_t)G8(c + 6);
        sprite(G16(c + 8), G16(c + 10), G16(c + 20), G16(c + 22), (uint16_t)G16(c + 12), (uint16_t)G16(c + 14),
               (uint16_t)G16(c + 16), (uint16_t)G16(c + 18), m == 1 ? 1 : m < 1 ? 0 : 2);
    }
    lifted();
}

/* ---- the ground ------------------------------------------------------------- */

static double clampd(double v, double lo, double hi_) { return v < lo ? lo : v > hi_ ? hi_ : v; }

/* The ground of tiles (0x454DCC), its lines' arithmetic at any height s below the middle of the screen, and the
 * one texture (0x454AA9) that the arena and some tracks use. A line's texture starts at u, v and goes on by du, dv a pixel. */
static void ground_line(int tiles, double s, double* u, double* v, double* du, double* dv) {
    double h = -G32(0x84F718), P = SIN(G16(0x84F784)), C = COS(G16(0x84F784)), sy = SIN(-G16(0x84F786)), cy = COS(-G16(0x84F786));
    double k = tiles ? s * 100 / 90 : s, unit = tiles ? 65536 / 46.875 : 65536 / 46.0;
    double D = h * (C * 386 - k * P) / (k * C + P * 386);
    double half = sqrt(h * h + D * D) * 160 / sqrt(k * k + (tiles ? 148996.0 : 149508.0)) * unit;
    D *= unit;
    *u = G32(0x84F714) * unit - (cy * half - sy * D) / 4096;
    *v = G32(0x84F71C) * unit + (sy * half + cy * D) / 4096;
    *du = cy * (half / 160) / 4096;
    *dv = -sy * (half / 160) / 4096;
}
static void ground(int tiles) {
    double h = -G32(0x84F718), P = SIN(G16(0x84F784)), C = COS(G16(0x84F784)), far_ = tiles ? 64000 : 16000;
    double top = clampd((h * C - P * far_) * 386 / (h * P + C * far_) * (tiles ? .9 : 1) + 2, tiles ? -99 : -100, 101);
    double roll = tiles ? clampd(G16(0x84F788) / 4.0, -16, 16) : 0;      /* the lean, in lines at the screen's edge */
    int first = tiles ? 99 : 100, end = tiles ? 102 + (int)(fabs(roll) * (1 + M / 160.0) + 1) : 100;
    static int lean[PICTURE_MAX_W];
    for (int X = 0; X < W; X++) lean[X] = floori(S * (tiles ? .5 - roll + ((double)X / S - M) * roll / 160 : 0));
    static const uint8_t* tile[1024];
    const uint8_t* flat = dos32_mem(0x73316C);
    if (tiles) for (int k = 0; k < 1024; k++) tile[k] = dos32_mem((uint32_t)G32(0x480F4C + (uint32_t)G32(0x96FAF4 + 4 * k)));
    top = S == 1 ? floor(top) : top;
    for (int R = ceili(top * S); R < end * S; R++) {
        double u, v, du, dv;
        ground_line(tiles, (double)R / S, &u, &v, &du, &dv);
        int64_t fu = (int64_t)((u - du * M) * 65536), fv = (int64_t)((v - dv * M) * 65536);      /* 32 bits of fraction */
        int64_t su = (int64_t)(du / S * 65536), sv = (int64_t)(dv / S * 65536);
        for (int X = 0; X < W; X++, fu += su, fv += sv) {
            int Y = first * S + R + lean[X];
            if (Y < 0 || Y >= H) continue;
            if (tiles) {
                int i = ((int)(fu >> 39) + 16) + ((int)(fv >> 39) + 16) * 32;
                hi[(size_t)Y * W + X] = tile[i & 1023][(fv >> 32 & 127) << 8 | (fu >> 32 & 127)];
            } else hi[(size_t)Y * W + X] = flat[(fv >> 32 & 255) << 8 | (fu >> 32 & 255)];
        }
    }
}
void dd_ground_tiles(void (*lifted)(void)) { int draw = G32(g_esp + 4) == 1; lifted(); if (on && draw) ground(1); }
void dd_ground_flat(void (*lifted)(void))  { int draw = G32(g_esp + 4) == 1; lifted(); if (on && draw) ground(0); }

/* ---- a picture's course ------------------------------------------------------ */

/* The settings, taken between pictures: never in the middle of one. */
static void settle(void) {
    int s = clampi(g_picture.scale, 1, PICTURE_MAX_SCALE), m = g_picture.wide ? PICTURE_MARGIN : 0;
    if (s != S || m != M) { S = s; M = m; W = (320 + 2 * M) * S; H = 200 * S; memset(hi, 0, sizeof hi); }
    on = S > 1 || M || g_picture.check;
}
const uint8_t* picture_get(int* w, int* h) { *w = W; *h = H; return on ? hi : NULL; }

void dd_background(void (*lifted)(void)) { in_sky = 1; lifted(); in_sky = 0; scene = 1; }     /* the race's sky and ground */

/* The list of shapes, drawn: the next list's corners start afresh. */
void dd_list(void (*lifted)(void)) { lifted(); gen++; }

/* 0x413CD6(0) blackens the screen and the buffer; so does 0x446652, a byte at a time. */
void dd_blank(void (*lifted)(void)) { if (!G8(g_esp + 4)) memset(hi, 0, sizeof hi); lifted(); }

/* Asked at every picture; it stays in there as long as the game is paused. */
void dd_pause(void (*lifted)(void)) {
    ULONGLONG t = GetTickCount64();
    paused = 1;
    lifted();
    paused = 0;
    if (GetTickCount64() - t > 100) was_paused = 1;
}

/* Called when a finished picture has gone to the screen: menus have no margins, so nothing old may stay in them. */
void picture_next(void) {
    settle();
    if (!scene) gen++;
    if (on && M && !scene && !paused)
        for (int Y = 0; Y < H; Y++) { memset(hi + (size_t)Y * W, 0, (size_t)(M * S)); memset(hi + (size_t)(Y + 1) * W - M * S, 0, (size_t)(M * S)); }
    scene = 0;
}

/* What part of the second buffer differs from the game's, in a thousandth: a check at the game's own size. */
int picture_differs(void) {
    if (!on || S != 1) return -1;
    int n = 0;
    for (int y = 0; y < 200; y++) for (int x = 0; x < 320; x++) n += hi[(size_t)y * W + x + M] != G8(BUFFER + y * 320 + x);
    return n * 1000 / 64000;
}

/* The camera's limits (0x43D706): the planes that decide what the game builds its list from, on both sides. */
void dd_camera(void (*lifted)(void)) {
    double half = 160 + M, len = sqrt(386.0 * 386 + half * half);
    static int was;
    if (M || was) {
        int a = (int)(-386.0 * 4096 / (int)len), b = (int)(-half * 4096 / (int)len);
        G16(0x84BE0C) = (int16_t)a; G16(0x84BE10) = (int16_t)b;
        G16(0x84BDFC) = (int16_t)-a; G16(0x84BE00) = (int16_t)b;
        was = M;
    }
    lifted();
}

/* ---- pictures between steps -------------------------------------------------- */

/* A sound, the disc's music: what the drawing starts as it goes is not memory to put back, so a picture between
 * steps starts none; the next step's does. */
void dd_not_between(void (*lifted)(void)) { if (picture_between) g_esp += 4; else lifted(); }

/* A step goes into the queue (0x47FE3F, 0x47FE41) every third tick, when the countdown at 0x47DEDC is out. The race
 * loop draws at once, a third of a step ahead; the two ticks that follow are two and three thirds. */
static int queued(void) { return G16(0x47FE41) != G16(0x47FE3F); }
static int ticks(void) { return 3 - G16(0x47DEDC); }
void dd_draw(void (*lifted)(void)) {
    static uint8_t *kept, *before;
    static uint8_t buffer[64000];
    uint32_t sp = g_esp;
    int smooth = g_picture.smooth && !picture_between;
    if (smooth) {                                          /* drawing moves the camera on: each picture of a step starts from here */
        if (!kept) { kept = malloc(recomp_image_size); before = malloc(recomp_image_size); }
        if (!kept || !before) exit(3);
        memcpy(before, dos32_mem(recomp_image_base), recomp_image_size);
    }
    LARGE_INTEGER t0, t1, f;
    QueryPerformanceCounter(&t0);
    was_paused = 0;
    lifted();
    QueryPerformanceCounter(&t1);
    QueryPerformanceFrequency(&f);
    picture_ms += (t1.QuadPart - t0.QuadPart) * 1000.0 / f.QuadPart;
    /* The chase camera's heading (0x881A14) goes 0x1C0/0x1000 of the way to the car's at every picture (0x43966F), and
     * not by thirds: a head start of `ahead` brings it a third of this step's turn further. */
    int32_t ahead = smooth ? (int32_t)((G32(0x881A14) - *(int32_t*)(before + 0x881A14 - recomp_image_base)) * 4096LL / (3 * (4096 - 0x1C0))) : 0;
    if (was_paused) return;                                /* the whole pause went by in there: not again */
    if (!smooth || G16(0x47DCE4) != -1 || G16(0x47DED8) != 1) return;     /* linked play keeps its own time */
    for (int k = ticks() + 1; k < 3; k++) {
        while (!queued() && ticks() < k) {
            Sleep(1);
            recomp_yield_hook();
        }
        if (queued()) return;
        void (*hook)(void) = recomp_yield_hook;
        uint32_t regs[8] = { g_eax, g_ebx, g_ecx, g_edx, g_esi, g_edi, g_ebp, g_esp };
        memcpy(kept, dos32_mem(recomp_image_base), recomp_image_size);
        recomp_yield_hook = NULL;                          /* no interrupt until the memory is back: the next poll has them */
        picture_between = 1;
        memcpy(buffer, dos32_mem(BUFFER), sizeof buffer);  /* the last picture, which this one's drawing first shows */
        memcpy(dos32_mem(recomp_image_base), before, recomp_image_size);
        memcpy(dos32_mem(BUFFER), buffer, sizeof buffer);
        G32(0x47DCFB) = 1 + k;
        G32(0x881A14) += k * ahead;
        g_esp = sp;                                        /* as it was called: its return address, and no arguments */
        G32(sp) = (int32_t)RECOMP_RETADDR;
        lifted();
        picture_between = 0;
        memcpy(buffer, dos32_mem(BUFFER), sizeof buffer);  /* the picture is kept: the next one shows it */
        memcpy(dos32_mem(recomp_image_base), kept, recomp_image_size);
        memcpy(dos32_mem(BUFFER), buffer, sizeof buffer);
        g_eax = regs[0]; g_ebx = regs[1]; g_ecx = regs[2]; g_edx = regs[3];
        g_esi = regs[4]; g_edi = regs[5]; g_ebp = regs[6]; g_esp = regs[7];
        recomp_yield_hook = hook;
    }
}
