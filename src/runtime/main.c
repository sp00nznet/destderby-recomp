/*
 * Destruction Derby recomp - the host.
 *
 * The game's lifted code runs on pcrecomp's DOS/4GW host (runtime/dos32),
 * which answers DOS, DPMI, the BIOS, the VGA, the timer, the keyboard and
 * MSCDEX. This file is the window around it (pcrecomp's presenter,
 * runtime/present: F12 scaling, F11 fullscreen, F10 settings, the pad), the
 * frame dos32 composes, the keys into it, the disc and its music, and the
 * switches test runs use.
 *
 * The game's drive C: is a data folder (default `data`) with GAMES\DERBY in it
 * as the CD's installer lays it out, copied from `game\derby` (tools/unpack.py)
 * the first time; D: is the disc's files, `game\cd`, read-only. The disc's CUE
 * and BINs in `game` are its CD audio (pcrecomp's runtime/cdda).
 *
 * Its sound effects are the Miles Sound System (AIL 3), answered at the
 * library's API by pcrecomp's mss.c (run_lift.py OVERRIDES).
 *
 *   derby [--game DIR] [--data DIR] [--cd DIR] [--args A] [--headless]
 *          [--seconds S] [--watchdog S] [--shot S FILE]... [--keys "S:key,..."]
 *          [--mailbox FILE] [--log] [--mute] [--wav FILE]
 *          [--hires 1..4] [--wide] [--smooth] [--check] [--states FILE] [--record FILE] [--replay FILE]
 *          [--scale MODE] [--look natural|vivid] [--fullscreen] [--windowed] [--classic] [--gdi] [--no-pad]
 *
 * --keys presses a key (or does what a line of the mailbox does, "40:peek 57C8EC 4") at S seconds of guest time: enter space esc up down
 * left right ctrl alt shift tab f1..f10, 0..9, a..z; key+S holds it S seconds,
 * +key presses it and leaves it down, -key lets it up. --watchdog ends the process S seconds after its
 * start, whatever the game is doing.
 */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "recomp_types.h"
#include "dos32.h"
#include "audio.h"
#include "bot.h"
#include "cdda.h"
#include "picture.h"
#include "present/present.h"

extern const uint32_t recomp_image_base, recomp_image_size, recomp_image_stack, recomp_entry_va;
extern const uint8_t recomp_image[];

static dos32_config cfg;
static int headless, mute;
static const char* wav;
static double seconds;
static volatile LONG exit_code;

/* ---- test runs ------------------------------------------------------------ */

typedef struct { double at; char what[MAX_PATH]; } due_t;
static due_t shots[256], keys[1024];
static int nshots, nkeys, ishot, ikey, held_key, mouse_x, mouse_y;   /* held_key -1: the mouse button */
static double release_at;

/* The picture, taken on the game's thread at each retrace: a page that is done. Read from another
 * thread at any time (dos32_frame), a mode X page is seen while its planes are being swapped. */
#define PIC_W 400
#define PIC_H 600
static CRITICAL_SECTION pic_lock;
static uint32_t pic[PIC_W * PIC_H];
static int pic_w = 320, pic_h = 200, pic_ok;
/* The same picture at the settings' size (picture.c), and the game's 320x200 of it: it stands for the
 * screen for as long as the screen's memory still holds that. */
static uint8_t fine[PICTURE_MAX_W * PICTURE_MAX_H], fine_of[64000];
static uint32_t fine_pal[256];
static int fine_w, fine_h, fine_on;
static void take_picture(void) {
    int w, h;
    EnterCriticalSection(&pic_lock);
    if (dos32_frame(pic, PIC_W, PIC_H, &w, &h)) { pic_w = w; pic_h = h; pic_ok = 1; }
    fine_on = fine_w && dos32_video_mode() == 0x13 && !memcmp(fine_of, dos32_mem(0xA0000), sizeof fine_of);
    if (fine_on) {
        recomp_out8(0x3C7, 0);           /* the VGA's 256 colors, 6 bits each */
        for (int i = 0; i < 256; i++) {
            uint32_t c = 0;
            for (int k = 0; k < 3; k++) { uint32_t v = recomp_in8(0x3C9) & 63; c = c << 8 | v << 2 | v >> 4; }
            fine_pal[i] = c;
        }
    }
    LeaveCriticalSection(&pic_lock);
}
/* The picture now, 0x00RRGGBB, in the settings' size when there is one. The lock is the caller's. */
static uint32_t* full_picture(int* w, int* h) {
    static uint32_t big[PICTURE_MAX_W * PICTURE_MAX_H];
    if (!fine_on) { *w = pic_w; *h = pic_h; return pic; }
    *w = fine_w; *h = fine_h;
    for (int i = 0; i < fine_w * fine_h; i++) big[i] = fine_pal[fine[i]];
    return big;
}


/* The game's copy of its finished picture to the screen (0x413D59) is one race frame, and
 * 0x4373E3 takes one simulation step from the queue the 70 Hz timer fills every third tick:
 * busy is the time from a frame's first step to its picture, the frame's work without the wait. */
static double now_s(void);
LONG steps;
static int race_step, trace, replaying;
static FILE *rec, *states;
static LONG frames;
static int differs, differs_sum, differs_n;       /* --check: thousandths of the picture */
static double busy, step_at, longest;     /* longest: seconds between two steps */
/* A race's steps, counted from where it began: `--record FILE` keeps the controls of every step (the eight words
 * the queue hands over), `--replay FILE` puts them back, and --states FILE writes the whole car table every
 * hundred, and prints its checksum: the same drive, whatever the picture's settings. For that the game's random numbers start over from
 * the step's number, and a picture is drawn for every step: how many are drawn must not count. */
static int proving(void) { return states || rec; }
static void race(void) {
    static int32_t opening = INT32_MAX;
    int32_t now = *(int32_t*)dos32_mem(0x885770);        /* the opening shot's way so far */
    uint8_t* controls = dos32_mem(0x881194);
    if (now < opening) { race_step = 0; if (rec) rewind(rec); if (states) rewind(states); }
    opening = now;
    if (rec && replaying) { if (fread(controls, 16, 1, rec) != 1) memset(controls, 0, 16); }
    else if (rec) fwrite(controls, 16, 1, rec);
    *(uint32_t*)dos32_mem(0x48104C) = ++race_step;
    if (race_step % 100 || !states) return;
    uint32_t h = 2166136261u;
    const uint8_t* cars = dos32_mem(0x7C1D3C);
    for (int k = 0; k < 20 * 0x13C; k++) {
        int f = k % 0x13C;                   /* not a car's corners as last drawn: only a car in view gets those */
        if ((f < 0x18 || f >= 0x48) && (f < 0x70 || f >= 0x7C)) h = (h ^ cars[k]) * 16777619u;
    }
    fwrite(cars, 0x13C, 20, states);
    printf("[state] step %d %08X\n", race_step, h);
}
void dd_queued(void (*lifted)(void)) {
    lifted();
    if (proving() && (int16_t)g_eax > 1) g_eax = 1;
}
void dd_step(void (*lifted)(void)) {
    static double last;
    double t = now_s();
    if (last && t - last > longest) longest = t - last;
    last = t;
    if (!step_at) step_at = t;
    steps++;
    lifted();
    if (proving()) race();
}
void dd_show(void (*lifted)(void)) {
    lifted();
    if (proving()) *(uint32_t*)dos32_mem(0x48104C) = race_step;
    frames++;
    if (step_at) busy += now_s() - step_at;
    step_at = 0;
    if (trace > 0) {                      /* `trace N`: where the next N pictures were drawn from */
        trace--;
        printf("[trace] %.3fs step %d part %d camera %d %d yaw %d\n", now_s(), (int)steps, *(int32_t*)dos32_mem(0x47DCFB),
               *(int32_t*)dos32_mem(0x84F714), *(int32_t*)dos32_mem(0x84F71C), *(int16_t*)dos32_mem(0x84F786));
    }
    int w, h;
    const uint8_t* p = picture_get(&w, &h);
    if (g_picture.check) {
        int d = picture_differs();
        if (d > differs) differs = d;
        differs_sum += d; differs_n++;
    }
    EnterCriticalSection(&pic_lock);
    fine_w = p ? w : 0; fine_h = h;
    if (p) { memcpy(fine, p, (size_t)w * h); memcpy(fine_of, dos32_mem(0xA0000), sizeof fine_of); }
    LeaveCriticalSection(&pic_lock);
    take_picture();
    picture_next();
}

static int key_code(const char* k) {
    static const struct { const char* n; int sc; } t[] = {
        {"enter",0x1C},{"space",0x39},{"esc",0x01},{"up",0xE048},{"down",0xE050},
        {"left",0xE04B},{"right",0xE04D},{"ctrl",0x1D},{"alt",0x38},{"shift",0x2A},
        {"tab",0x0F},{"y",0x15},{"n",0x31},{"f1",0x3B},{"f2",0x3C},{"f3",0x3D},{"f4",0x3E},
        {"f5",0x3F},{"f6",0x40},{"f7",0x41},{"f8",0x42},{"f9",0x43},{"f10",0x44}};
    for (unsigned i = 0; i < sizeof t / sizeof t[0]; i++) if (!_stricmp(k, t[i].n)) return t[i].sc;
    if (k[0] == '0' && k[1] == 'x') return (int)strtol(k, NULL, 16);   /* a raw scancode */
    if (k[0] >= '1' && k[0] <= '9' && !k[1]) return 0x02 + (k[0] - '1');
    if (k[0] == '0' && !k[1]) return 0x0B;
    if (k[0] && !k[1]) {
        static const char row[] = "qwertyuiop\0\0\0\0asdfghjkl\0\0\0\0\0zxcvbnm";
        const char* p = memchr(row, k[0] | 0x20, sizeof row);
        if (p) return 0x10 + (int)(p - row);
    }
    return 0;
}

static void write_bmp(const char* path) {
    if (g_picture.check && !strstr(path, ".own.")) {     /* the game's own beside it */
        char own[MAX_PATH + 8];
        snprintf(own, sizeof own, "%s.own.bmp", path);
        write_bmp(own);
    }
    int w, h;
    static uint32_t frame[PICTURE_MAX_W * PICTURE_MAX_H];
    if (!pic_ok) { printf("[shot] no graphics mode yet (mode %02X)\n", dos32_video_mode()); return; }
    EnterCriticalSection(&pic_lock);
    int f_on = fine_on;
    if (strstr(path, ".own.")) fine_on = 0;
    uint32_t* now = full_picture(&w, &h);
    fine_on = f_on;
    memcpy(frame, now, (size_t)w * h * 4);
    LeaveCriticalSection(&pic_lock);
    FILE* f = fopen(path, "wb");
    if (!f) return;
    uint32_t stride = ((uint32_t)w * 3 + 3) & ~3u, size = stride * h;
    BITMAPINFOHEADER bh = { sizeof bh, w, h, 1, 24, BI_RGB };
    BITMAPFILEHEADER fh = { 0x4D42, sizeof fh + sizeof bh + size, 0, 0, sizeof fh + sizeof bh };
    fwrite(&fh, sizeof fh, 1, f);
    fwrite(&bh, sizeof bh, 1, f);
    uint8_t* row = calloc(1, stride);
    for (int y = h - 1; y >= 0; y--) {
        for (int x = 0; x < w; x++) {
            uint32_t p = frame[y * w + x];
            row[x * 3] = (uint8_t)p; row[x * 3 + 1] = (uint8_t)(p >> 8); row[x * 3 + 2] = (uint8_t)(p >> 16);
        }
        fwrite(row, stride, 1, f);
    }
    free(row);
    fclose(f);
    printf("[shot] %dx%d mode %02X -> %s\n", w, h, dos32_video_mode(), path);
}

/* Test runs: what is due, on a thread of its own (the game waits for long stretches without
 * touching the retrace, so nothing it does can be the clock). */
static LARGE_INTEGER qpf, qp0;
static double now_s(void) {
    LARGE_INTEGER t;
    QueryPerformanceCounter(&t);
    return (double)(t.QuadPart - qp0.QuadPart) / qpf.QuadPart;
}

/* --mailbox FILE: lines dropped into FILE while the game runs are done as they
 * arrive, 0.4 s apart: a key or mouse action as in --keys, `when` and `until` (waiting), `shot PATH`,
 * `burst N DT PREFIX`, `where` (the lifted function running and the code
 * addresses on the guest stack), `peek ADDR N`, `poke ADDR V` (a dword), `dump FILE`, `vga`, `bot follow`,
 * `bot again`, `bot hunt` and `bot off` (bot.c's test player) or `quit`. The file is deleted when read. Drives a headless run step by step. */
static char mailbox[MAX_PATH];
/* One line of the mailbox, or a --keys entry, that is not a key: 1 if it was one. */
static int command(const char* line, double t) {
    if (!strncmp(line, "shot ", 5)) write_bmp(line + 5);
    else if (!strncmp(line, "burst ", 6)) {   /* burst N DT PREFIX: N shots DT s apart, PREFIX00.bmp.. */
        int n; double dt; char pre[MAX_PATH];
        if (sscanf(line + 6, "%d %lf %259s", &n, &dt, pre) == 3)
            for (int k = 0; k < n && nshots < 256; k++, nshots++) {
                shots[nshots].at = t + k * dt;
                snprintf(shots[nshots].what, MAX_PATH, "%s%02d.bmp", pre, k);
            }
    }
    else if (!strcmp(line, "quit")) dos32_quit = 1;
    else if (headless && !strncmp(line, "ptest ", 6)) present_test(line + 6);   /* the picture now, drawn at every scaling, into DIR; with a window its thread owns the device */
    else if (!strcmp(line, "fps")) {     /* race frames and simulation steps since the last `fps` */
        static LONG f0, s0; static double t0, b0;
        t = now_s();
        printf("[fps] %.3fs %.2f frames and %.2f steps a second, %.2f ms from a step to its picture, %.2f ms to draw a step's, longest wait for a step %.3f s\n", t, (frames - f0) / (t - t0),
               (steps - s0) / (t - t0), frames > f0 ? (busy - b0) * 1000 / (frames - f0) : 0.0,
               steps > s0 ? picture_ms / (steps - s0) : 0.0, longest);
        picture_ms = 0;
        if (g_picture.check) printf("[check] the second picture differs from the game's in %.1f%% of its pixels, %.1f%% at most\n", differs_n ? differs_sum / 10.0 / differs_n : 0, differs / 10.0);
        longest = 0; differs = differs_sum = differs_n = 0;
        f0 = frames; s0 = steps; t0 = t; b0 = busy;
    }
    else if (!strcmp(line, "vga")) dos32_vga_dump();
    else if (!strncmp(line, "trace ", 6)) trace = atoi(line + 6);
    else if (!strncmp(line, "hires ", 6)) g_picture.scale = atoi(line + 6);
    else if (!strncmp(line, "wide ", 5)) g_picture.wide = atoi(line + 5);
    else if (!strncmp(line, "smooth ", 7)) g_picture.smooth = atoi(line + 7);
    else if (!strncmp(line, "dump ", 5)) {   /* dump FILE: the program's image and data as they are now */
        FILE* d = fopen(line + 5, "wb");
        if (d) { fwrite(dos32_mem(recomp_image_base), 1, recomp_image_size, d); fclose(d); printf("[dump] %.3fs %s\n", now_s(), line + 5); }
    }
    else if (!strncmp(line, "peek ", 5)) {   /* peek ADDR N: N guest dwords */
        unsigned a = 0, n = 1;
        sscanf(line + 5, "%x %u", &a, &n);
        printf("[peek] %.3fs %08X:", now_s(), a);
        for (unsigned k = 0; k < n && k < 64; k++) printf(" %08X", *(uint32_t*)dos32_mem(a + 4 * k));
        printf("\n");
    }
    else if (!strncmp(line, "poke ", 5)) {
        unsigned a = 0, v = 0;
        if (sscanf(line + 5, "%x %x", &a, &v) == 2) *(uint32_t*)dos32_mem(a) = v;
    }
    else if (!strcmp(line, "where")) {   /* the lifted function running, and code addresses on the stack */
        extern uint32_t g_cur_func, g_esp;
        printf("[where] in 0x%08X, esp 0x%08X:", g_cur_func, g_esp);
        for (int k = 0; k < 64; k++) {
            uint32_t v = *(uint32_t*)dos32_mem(g_esp + 4 * k);
            if (v >= recomp_image_base && v < recomp_image_base + 0x62622) printf(" %08X", v);
        }
        printf("\n");
    }
    else return bot_command(line);
    return 1;
}
static void read_mailbox(double t) {
    char line[MAX_PATH], mine[MAX_PATH + 4];
    snprintf(mine, sizeof mine, "%s.in", mailbox);   /* taken by renaming it: the next one can't be lost */
    if (!MoveFileExA(mailbox, mine, MOVEFILE_REPLACE_EXISTING)) return;
    FILE* f = fopen(mine, "r");
    if (!f) return;
    double at = t;
    while (fgets(line, sizeof line, f)) {
        line[strcspn(line, "\r\n")] = 0;
        if (command(line, t)) continue;
        if (line[0] && nkeys < 1024) {
            keys[nkeys].at = at;
            strcpy(keys[nkeys++].what, line);
            at += 0.4;
        }
    }
    fclose(f);
    remove(mine);
}

/* The script's clock leaves out the time the machine held the program up (a slow disk), so its
 * keys still meet the screens they are for. `fps` measures by the real one. */
static double lost;                       /* what script_now leaves out */
static double script_now(void) {
    static double prev;
    double t = now_s();
    if (t - prev > 0.5) { lost += t - prev; printf("[script] %.1fs: held up for %.1f s\n", t, t - prev); }
    prev = t;
    return t - lost;
}

/* `when ADDR V` holds the script until the guest word at ADDR is V (hex), `until KEY ADDR V` presses KEY
 * every 2 s till then: a menu that takes its time, or drops a key, can't put the script out of step. */
static int waiting(double t) {
    static double since, next;
    char key[16]; unsigned a, v;
    const char* w = keys[ikey].what;
    int until = sscanf(w, "until %15s %x %x", key, &a, &v) == 3;
    if (!until && sscanf(w, "when %x %x", &a, &v) != 2) return 0;
    if (!since) { since = t; next = t; }
    if (*(uint16_t*)dos32_mem(a) != v) {
        if (until && t >= next) { int sc = key_code(key); dos32_key(sc, 1); held_key = sc; release_at = t + 0.15; next = t + 2; }
        return 1;
    }
    printf("[keys] %.1fs %s: after %.1f s\n", t, w, t - since);
    lost += t - since; since = 0;
    ikey++;
    return 1;
}

static void script_step(void) {
    double t = script_now();
    static int tick;
    bot_step(t);
    if (mailbox[0] && ++tick % 40 == 0) read_mailbox(t);
    while (ishot < nshots && t >= shots[ishot].at) write_bmp(shots[ishot++].what);
    if (held_key && t >= release_at) {
        if (held_key < 0) dos32_mouse(mouse_x, mouse_y, 0); else dos32_key(held_key, 0);
        held_key = 0;
    }
    while (!held_key && ikey < nkeys && t >= keys[ikey].at) {
        if (waiting(t)) return;
        if (command(keys[ikey].what, t)) { ikey++; continue; }
        if (keys[ikey].what[0] == '+' || keys[ikey].what[0] == '-') {   /* +key goes down and stays, -key comes up */
            int sc = key_code(keys[ikey].what + 1);
            printf("[keys] %.1fs %s\n", t, keys[ikey].what);
            if (sc) dos32_key(sc, keys[ikey].what[0] == '+');
            ikey++;
            continue;
        }
        char* hold = strchr(keys[ikey].what, '+');   /* key+S: hold it S seconds */
        double dur = hold ? (*hold = 0, atof(hold + 1)) : 0.15;
        int mx, my;
        const char* w = keys[ikey].what;
        if (sscanf(w, "click@%d;%d", &mx, &my) == 2 || sscanf(w, "rclick@%d;%d", &mx, &my) == 2 ||
            sscanf(w, "move@%d;%d", &mx, &my) == 2) {
            int click = w[0] == 'c' ? 1 : w[0] == 'r' ? 2 : 0;   /* screen pixels of the 320x200 frame */
            printf("[keys] %.1fs %s\n", t, keys[ikey].what);
            ikey++;
            dos32_mouse(mx, my, click);
            if (click) { held_key = -1; release_at = t + dur; mouse_x = mx; mouse_y = my; }
            continue;
        }
        int sc = key_code(keys[ikey].what);
        printf("[keys] %.1fs %s\n", t, keys[ikey].what);
        ikey++;
        if (sc) { dos32_key(sc, 1); held_key = sc; release_at = t + dur; }
    }
    if (seconds > 0 && t >= seconds) { printf("[derby] %.0f s: done\n", seconds); dos32_quit = 1; }
}

static DWORD WINAPI script_thread(LPVOID p) {
    (void)p;
    for (;;) { script_step(); Sleep(5); }
}

static int parse_due(const char* s, due_t* d, int n, int max) {
    while (s && *s && n < max) {
        char* end;
        d[n].at = strtod(s, &end);
        if (*end != ':') break;
        s = end + 1;
        int k = 0;
        while (*s && *s != ',' && k < MAX_PATH - 1) d[n].what[k++] = *s++;
        d[n].what[k] = 0;
        n++;
        if (*s == ',') s++;
    }
    return n;
}

static void dd_mute(int on) { audio_master(on ? 0 : 127); }

/* ---- the window: pcrecomp's presenter --------------------------------------- */

static int dd_frame(present_frame* f) {
    static uint32_t shown[PICTURE_MAX_W * PICTURE_MAX_H];   /* the presenter draws from it after we return */
    int w, h;
    memset(f, 0, sizeof *f);
    EnterCriticalSection(&pic_lock);
    uint32_t* now = full_picture(&w, &h);
    memcpy(shown, now, (size_t)w * h * 4);
    LeaveCriticalSection(&pic_lock);
    f->px = shown; f->w = w; f->h = h; f->bpp = 32;
    f->aspect_w = 4; f->aspect_h = 3;    /* 320x200's tall pixels */
    if (w * 5 > h * 9) { f->aspect_w = w * 5; f->aspect_h = h * 6; }     /* the wide view's: 5:6 each */
    return 1;
}

/* The pad (pcrecomp's mapper, controller.ini beside the exe), on the game's keys. */
#define PAD_KEYS "; Destruction Derby's Xbox controller (pcrecomp's mapper): each input presses a key.\r\n" \
    "stick_up = UPARROW\r\nstick_down = DOWNARROW\r\nstick_left = LEFTARROW\r\nstick_right = RIGHTARROW\r\n" \
    "dpad_up = UPARROW\r\ndpad_down = DOWNARROW\r\ndpad_left = LEFTARROW\r\ndpad_right = RIGHTARROW\r\n" \
    "a = ENTER\r\nrt = A\r\nlt = Z\r\nx = Z\r\ny = F2\r\nstart = ENTER\r\n"

/* F10's items of the game's picture (picture.h), kept in derby.ini's [picture]. */
enum { ID_SCALE = 100, ID_WIDE = 110, ID_SMOOTH = 111 };
static void dd_menu(void* m) {
    HMENU sub = CreatePopupMenu();
    for (int k = 1; k <= PICTURE_MAX_SCALE; k++) {
        char name[64];
        snprintf(name, sizeof name, k == 1 ? "%dx%d (as it was)" : "%dx%d", 320 * k, 200 * k);
        AppendMenuA(sub, MF_STRING | (g_picture.scale == k ? MF_CHECKED : 0), ID_SCALE + k, name);
    }
    AppendMenuA(m, MF_POPUP, (UINT_PTR)sub, "Drawn at");
    AppendMenuA(m, MF_STRING | (g_picture.wide ? MF_CHECKED : 0), ID_WIDE, "Widescreen (sees more of the track)");
    AppendMenuA(m, MF_STRING | (g_picture.smooth ? MF_CHECKED : 0), ID_SMOOTH, "Smooth motion (70 pictures a second)");
}
static const char* picture_ini = "picture";     /* the section they are saved in */
static void dd_command(int id) {
    if (id > ID_SCALE && id <= ID_SCALE + PICTURE_MAX_SCALE) present_ini_set_int(picture_ini, "scale", g_picture.scale = id - ID_SCALE);
    else if (id == ID_WIDE) present_ini_set_int(picture_ini, "wide", g_picture.wide = !g_picture.wide);
    else if (id == ID_SMOOTH) present_ini_set_int(picture_ini, "smooth", g_picture.smooth = !g_picture.smooth);
}

present_hooks present_title = {
    .name = "Destruction Derby",
    .ini = "derby.ini",
    .section = "display",
    .frame = dd_frame,
    .key = dos32_key,
    .mouse = dos32_mouse,
    .mute = dd_mute,
    .menu = dd_menu,
    .command = dd_command,
};

static const char* prog_args = NULL;

/* The data folder: a copy of the unpacked game, made the first time. */
static void copy_tree(const char* from, const char* to) {
    char pat[MAX_PATH], a[MAX_PATH], b[MAX_PATH];
    WIN32_FIND_DATAA fd;
    CreateDirectoryA(to, NULL);
    snprintf(pat, MAX_PATH, "%s\\*", from);
    HANDLE f = FindFirstFileA(pat, &fd);
    if (f == INVALID_HANDLE_VALUE) return;
    do {
        if (fd.cFileName[0] == '.') continue;
        snprintf(a, MAX_PATH, "%s\\%s", from, fd.cFileName);
        snprintf(b, MAX_PATH, "%s\\%s", to, fd.cFileName);
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) copy_tree(a, b);
        else CopyFileA(a, b, TRUE);
    } while (FindNextFileA(f, &fd));
    FindClose(f);
}

/* ---- the disc's music ------------------------------------------------------- */

static CRITICAL_SECTION cd_lock;       /* the game's thread asks, the mixer's plays */
static void cd_gen(int16_t* out, int frames, void* user) {
    (void)user;
    memset(out, 0, (size_t)frames * 4);
    EnterCriticalSection(&cd_lock);
    cdda_mix(out, frames, audio_rate());
    LeaveCriticalSection(&cd_lock);
}
static void cd_play(int track, uint32_t offset, uint32_t count) {
    EnterCriticalSection(&cd_lock);
    if (track) cdda_play(cdda_track_start(track) + offset, count); else cdda_stop();
    LeaveCriticalSection(&cd_lock);
}
static void cd_open(const char* dir) {
    static uint32_t len[99];
    InitializeCriticalSection(&cd_lock);
    if (!cdda_find(dir)) { printf("no CUE in %s: no CD music\n", dir); return; }
    int n = cdda_tracks();
    for (int t = 1; t <= n; t++) len[t - 1] = cdda_track_start(t + 1) - cdda_track_start(t);
    dos32_cd_tracks(n, len);
    dos32_cd_play = cd_play;
    audio_play_gen(cd_gen, NULL, 127);
    printf("CD audio: %d tracks\n", n);
}

static DWORD WINAPI watchdog(LPVOID s) {
    Sleep((DWORD)(uintptr_t)s * 1000);
    printf("[derby] watchdog\n");
    TerminateProcess(GetCurrentProcess(), 124);
    return 0;
}

static DWORD WINAPI game_thread(LPVOID p) {
    (void)p;
    cfg.args = prog_args ? prog_args : "";
    exit_code = dos32_run(&cfg);
    printf("[derby] exited (%ld)\n", exit_code);
    if (!headless) present_close();
    return 0;
}

int main(int argc, char** argv) {
    const char* game = "game";
    const char* data = "data";
    const char* cd = NULL;
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX | SEM_NOOPENFILEERRORBOX);
    setvbuf(stdout, NULL, _IONBF, 0);
    setvbuf(stderr, NULL, _IONBF, 0);   /* the presenter's lines, in order, in a redirected log */
    present_load_settings();             /* derby.ini; the options below override it */
    g_picture.scale = present_ini_int("picture", "scale", 1);
    g_picture.wide = present_ini_int("picture", "wide", 0);
    g_picture.smooth = present_ini_int("picture", "smooth", 0);
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--headless")) headless = 1;
        else if (!strcmp(argv[i], "--classic")) {      /* the game as it was, in the monitor's plain pixels, whatever the ini says */
            g_picture.scale = 1; g_picture.wide = g_picture.smooth = 0;
            picture_ini = "classic picture";
            present_title.section = "classic";     /* what is changed here is saved there: the player's settings stay */
            char* v[] = { argv[0], "--scale", "nearest", "--look", "natural" };
            for (int k = 1; k < 5; k++) present_arg(5, v, &k);
        }
        else if (present_arg(argc, argv, &i)) {}   /* --scale, --fullscreen, --gdi... */
        else if (!strcmp(argv[i], "--hires") && i + 1 < argc) g_picture.scale = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--wide")) g_picture.wide = 1;
        else if (!strcmp(argv[i], "--smooth")) g_picture.smooth = 1;
        else if (!strcmp(argv[i], "--check")) g_picture.check = 1;
        else if (!strcmp(argv[i], "--states") && i + 1 < argc) states = fopen(argv[++i], "wb");
        else if (!strcmp(argv[i], "--record") && i + 1 < argc) rec = fopen(argv[++i], "wb");
        else if (!strcmp(argv[i], "--replay") && i + 1 < argc) { rec = fopen(argv[++i], "rb"); replaying = 1; }
        else if (!strcmp(argv[i], "--log")) cfg.log = 1;
        else if (!strcmp(argv[i], "--mute")) mute = 1;
        else if (!strcmp(argv[i], "--wav") && i + 1 < argc) wav = argv[++i];
        else if (!strcmp(argv[i], "--game") && i + 1 < argc) game = argv[++i];
        else if (!strcmp(argv[i], "--data") && i + 1 < argc) data = argv[++i];
        else if (!strcmp(argv[i], "--cd") && i + 1 < argc) cd = argv[++i];
        else if (!strcmp(argv[i], "--watchdog") && i + 1 < argc)
            CloseHandle(CreateThread(NULL, 0, watchdog, (LPVOID)(uintptr_t)atoi(argv[++i]), 0, NULL));
        else if (!strcmp(argv[i], "--args") && i + 1 < argc) prog_args = argv[++i];
        else if (!strcmp(argv[i], "--seconds") && i + 1 < argc) seconds = atof(argv[++i]);
        else if (!strcmp(argv[i], "--shot") && i + 2 < argc && nshots < 256) {
            shots[nshots].at = atof(argv[++i]);
            GetFullPathNameA(argv[++i], MAX_PATH, shots[nshots++].what, NULL);
        } else if (!strcmp(argv[i], "--keys") && i + 1 < argc) nkeys = parse_due(argv[++i], keys, nkeys, 1024);
        else if (!strcmp(argv[i], "--mailbox") && i + 1 < argc) GetFullPathNameA(argv[++i], MAX_PATH, mailbox, NULL);
        else {
            printf("usage: derby [--game DIR] [--data DIR] [--cd DIR] [--args A] [--headless] [--seconds S] [--watchdog S]\n"
                   "       [--shot S FILE] [--keys \"S:key,...\"] [--mailbox FILE] [--log] [--mute] [--wav FILE]\n"
                   "       [--hires 1..4] [--wide] [--smooth] [--check] [--states FILE] [--record FILE] [--replay FILE]\n"
                   "       [--scale MODE] [--look natural|vivid] [--fullscreen] [--windowed] [--classic] [--gdi] [--no-pad]\n");
            return 1;
        }
    }
    static char root[MAX_PATH], src[MAX_PATH], disc[MAX_PATH], probe[MAX_PATH];
    GetFullPathNameA(data, MAX_PATH, root, NULL);
    GetFullPathNameA(game, MAX_PATH, src, NULL);
    if (cd) GetFullPathNameA(cd, MAX_PATH, disc, NULL); else snprintf(disc, MAX_PATH, "%s\\cd", src);
    snprintf(probe, MAX_PATH, "%s\\DD.ZIP", disc);
    if (GetFileAttributesA(probe) == INVALID_FILE_ATTRIBUTES) {
        printf("Destruction Derby recomp: no %s. Run Setup.cmd, or tools\\unpack.py with your CD.\n", probe);
        return 1;
    }
    char from[MAX_PATH], to[MAX_PATH];
    snprintf(from, MAX_PATH, "%s\\derby", src);
    snprintf(to, MAX_PATH, "%s\\GAMES", root);
    CreateDirectoryA(root, NULL);
    CreateDirectoryA(to, NULL);
    snprintf(to, MAX_PATH, "%s\\GAMES\\DERBY", root);
    snprintf(probe, MAX_PATH, "%s\\DD.EXE", to);      /* copied last */
    if (GetFileAttributesA(probe) == INVALID_FILE_ATTRIBUTES) {
        printf("Destruction Derby recomp: making the data folder %s from %s\n", to, from);
        copy_tree(from, to);
    }
    cfg.root = root;
    cfg.cd = disc;
    cfg.cwd = "\\GAMES\\DERBY";
    cfg.progname = "C:\\GAMES\\DERBY\\DD.EXE";
    cfg.image = recomp_image;
    cfg.image_base = recomp_image_base;
    cfg.image_size = recomp_image_size;
    cfg.entry = recomp_entry_va;
    cfg.stack = recomp_image_stack;
    InitializeCriticalSection(&pic_lock);
    dos32_on_retrace = take_picture;
    QueryPerformanceFrequency(&qpf);
    QueryPerformanceCounter(&qp0);
    printf("Destruction Derby recomp: %s as C:\\, %s as D:\\\n", root, disc);

    if (getenv("PCRECOMP_MUTE") && atoi(getenv("PCRECOMP_MUTE"))) mute = 1;
    audio_init(headless || mute);        /* a sound device unless headless or muted */
    cd_open(src);
    audio_pump(wav);                     /* without one, the mix at the clock's pace (and --wav) */

    if (mailbox[0] || nkeys || nshots || seconds > 0) CloseHandle(CreateThread(NULL, 0, script_thread, NULL, 0, NULL));
    HANDLE t = CreateThread(NULL, 256u << 20, game_thread, NULL, STACK_SIZE_PARAM_IS_A_RESERVATION, NULL);
    if (headless) { WaitForSingleObject(t, INFINITE); return (int)exit_code; }
    present_pad_keys(PAD_KEYS);
    present_run();                       /* until the window closes, or the game ends */
    dos32_quit = 1;
    WaitForSingleObject(t, 5000);
    return (int)exit_code;
}
