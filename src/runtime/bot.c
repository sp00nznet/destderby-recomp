/*
 * bot.c - the test player: drives car 0 with the game's own keys (A, Z, left, right), for scripted runs.
 *
 *   bot follow   round the track in the trail of the cars ahead (a race)
 *   bot again    round the trail of an earlier race (Time Trials has no other car)
 *   bot hunt     at the nearest car, again and again (the Bowl)
 *   bot off
 *
 * It reads the game's table of cars, 0x13C bytes each. When the car has not moved for a while,
 * or faces away from where it is going, it backs off, steering the other way. Every second it prints where everybody is.
 */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "bot.h"
#include "dos32.h"

#define CARS 20
#define CAR(n, off) (0x7C1D3C + (n) * 0x13C + (off))
#define G32(va) (*(int32_t*)dos32_mem(va))
#define G16(va) (*(uint16_t*)dos32_mem(va))
#define YAW(n) G32(CAR(n, 0x04))          /* 4096 a turn, counted on; 0 is +z, 1024 is -x */
#define X(n) G32(CAR(n, 0x08))
#define Z(n) G32(CAR(n, 0x10))
#define PLACE(n) G16(CAR(n, 0x138))
#define DAMAGE(n, k) G16(CAR(n, 0x110 + 2 * (k)))   /* six parts of the car */

enum { K_GO = 0x1E, K_BRAKE = 0x2C, K_LEFT = 0xE04B, K_RIGHT = 0xE04D };
static int mode;                          /* 0 off, 1 follow, 2 hunt */
static int down[4];
static void hold(int k, int on) {
    static const int sc[4] = { K_GO, K_BRAKE, K_LEFT, K_RIGHT };
    if (down[k] != on) dos32_key(sc[k], down[k] = on);
}

#define TRAIL 4096
static int trail[TRAIL][2], trail_n;      /* where the leading car went, a point every 400 or so */
static int at;

int bot_command(const char* line) {
    if (strncmp(line, "bot ", 4)) return 0;
    int again = !strcmp(line + 4, "again");
    mode = again || !strcmp(line + 4, "follow") ? 1 : !strcmp(line + 4, "hunt") ? 2 : 0;
    if (mode && !again) trail_n = at = 0;
    if (!mode) for (int k = 0; k < 4; k++) hold(k, 0);
    printf("[bot] %s\n", line + 4);
    return 1;
}

static double dist(int x, int z) { return hypot(x - X(0), z - Z(0)); }

void bot_step(double t) {
    static double said, still_since, back_until;
    static int sx, sz;
    if (!mode) return;
    int cars = 0;
    while (cars < CARS && G16(CAR(cars, 0x54)) && (cars == 0 || PLACE(cars) != 0 || X(cars) != 0)) cars++;
    if (cars < 2) return;

    int tx = 0, tz = 0;
    if (mode == 2) {
        int best = 1;
        for (int n = 1; n < cars; n++) if (dist(X(n), Z(n)) < dist(X(best), Z(best))) best = n;
        tx = X(best); tz = Z(best);
    } else {
        /* the trail: the car placed first writes it, for one lap; then it is driven round and round */
        static int lead;
        if (!trail_n) { lead = 1; for (int n = 1; n < cars; n++) if (PLACE(n) < PLACE(lead)) lead = n; }
        int lx = X(lead), lz = Z(lead);
        int closed = trail_n > 40 && hypot(trail[trail_n - 1][0] - trail[0][0], trail[trail_n - 1][1] - trail[0][1]) < 1200;
        if (!closed && trail_n < TRAIL && (!trail_n || hypot(lx - trail[trail_n - 1][0], lz - trail[trail_n - 1][1]) >= 400)) {
            trail[trail_n][0] = lx; trail[trail_n++][1] = lz;
        }
        int near = 0;
        for (int i = 0; i < trail_n; i++)
            if (dist(trail[i][0], trail[i][1]) < dist(trail[near][0], trail[near][1])) near = i;
        at = near;
        int k = near + 4;
        k = closed ? k % trail_n : k < trail_n ? k : trail_n - 1;
        tx = trail[k][0]; tz = trail[k][1];
    }
    int want = (int)(atan2(-(double)(tx - X(0)), tz - Z(0)) * 2048 / 3.14159265);
    int a = ((want - YAW(0) + 2048) & 4095) - 2048;       /* how far to turn; more yaw is left */

    if (hypot(X(0) - sx, Z(0) - sz) > 150) { sx = X(0); sz = Z(0); still_since = t; }
    if (t - still_since > 2 && t > back_until) { back_until = t + 1.5; still_since = t + 1.5; }
    if ((a > 1000 || a < -1000) && t > back_until + 1.5) back_until = t + 1.2;   /* facing the wrong way */
    int back = t < back_until;
    hold(0, !back);
    hold(1, back);
    hold(2, back ? a < 0 : a > 60);
    hold(3, back ? a >= 0 : a < -60);

    if (t - said >= 1) {
        said = t;
        printf("[bot] %.1fs at %d,%d yaw %d to %d,%d turn %d%s place %d of %d damage", t, X(0), Z(0), YAW(0), tx, tz, a,
               back ? " back" : "", PLACE(0), cars);
        for (int k = 0; k < 6; k++) printf(" %d", DAMAGE(0, k));
        extern long steps;
        printf(" trail %d/%d step %ld tick %u pad %04X keys %02X%02X%02X%02X car1 %d,%d\n", at, trail_n, steps, G16(0x78EE72), G16(0x881198),
               *(uint8_t*)dos32_mem(0x57C8EC + K_GO), *(uint8_t*)dos32_mem(0x57C8EC + K_BRAKE), *(uint8_t*)dos32_mem(0x57C8EC + 0x4B),
               *(uint8_t*)dos32_mem(0x57C8EC + 0x4D), X(1), Z(1));
    }
}
