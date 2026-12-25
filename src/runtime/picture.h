/* picture.h - the settings that change the game's picture: see picture.c. */
#pragma once
#include <stdint.h>

#define PICTURE_MAX_SCALE 4
#define PICTURE_MARGIN 53                 /* widescreen: 426 of the game's pixels, 16:9 */
#define PICTURE_MAX_W ((320 + 2 * PICTURE_MARGIN) * PICTURE_MAX_SCALE)
#define PICTURE_MAX_H (200 * PICTURE_MAX_SCALE)

/* scale: the game's drawing at 320x200 times 1 to 4; wide: 16:9, more of the track on both sides;
 * smooth: a picture at every tick of the game's 70 Hz timer, not every third; check: draw the second
 * buffer even at 1, with the game's whole corners, to compare the two. */
typedef struct { int scale, wide, smooth, check; } picture_settings;
extern picture_settings g_picture;
extern int picture_between;
extern double picture_ms;

const uint8_t* picture_get(int* w, int* h);   /* the second buffer, 8 bits a pixel; NULL: not in use */
void picture_next(void);
int picture_differs(void);
