// SPDX-License-Identifier: BSD-3-Clause
// Copyright (c) 2026 Parrot Cart
//
// adcv.c -- see adcv.h.
//
// The arcade's monitor is black and white behind a cyan overlay (MAME's
// astdelux.lay multiplies the screen by 0.53, 1.0, 1.0), so the lines are
// the TMS9918's cyan on black. A TMS9918 cell has one foreground colour per
// 8 pixels, so the whole picture is one colour, and only the patterns
// change from picture to picture.
#include "adcv.h"

#include <string.h>

#include "avgdvg/vgdraw.h"

#define ADCV_FG 7                       // cyan
#define ADCV_COL ((ADCV_FG << 4) | ARC_BLACK)

adcv_stats_t adcv_stats;
static vgdraw_t d;
static uint8_t kept[2][ARC_BYTES];
static int64_t kx, ky;                  // MAME's 16.16 units to pixels (<< 40)
static int lastx, lasty;

void adcv_init(void) {
    vgdraw_init(&d, 1045, 789);
    memset(d.col, ADCV_COL, sizeof d.col);
    kx = ((int64_t)ADCV_W << 40) / ((int64_t)1045 << 16);
    ky = ((int64_t)ADCV_H << 40) / ((int64_t)789 << 16);
    memset(kept, 0, sizeof kept);
    memset(&adcv_stats, 0, sizeof adcv_stats);
}

// MAME's vector device: a line from each point to the next one whose
// intensity isn't 0. A line of no length is a dot (the shots, and the
// pieces of a ship that blows up): 2 x 2 pixels here, as a single pixel is
// hard to see on a TV and the arcade's are its brightest points.
void adcv_point(int x, int y, uint32_t rgb, int intensity) {
    (void)rgb;
    const int px = ADCV_X0 + (int)(((int64_t)x * kx) >> 40), py = ADCV_Y0 + (int)(((int64_t)y * ky) >> 40);
    if (intensity > 0) {
        adcv_stats.points_z[(intensity >> 4) & 15]++;
        if (px == lastx && py == lasty) {
            adcv_stats.dots++;
            vgdraw_line(&d, px, py, px + 1, py, ADCV_COL);
            vgdraw_line(&d, px, py + 1, px + 1, py + 1, ADCV_COL);
        } else {
            vgdraw_line(&d, lastx, lasty, px, py, ADCV_COL);
        }
    }
    lastx = px;
    lasty = py;
}

void adcv_clear(void) {
    adcv_stats.lines = d.lines;
    if (d.lines > adcv_stats.most_lines) adcv_stats.most_lines = d.lines;
    adcv_stats.dots = 0;
    vgdraw_clear(&d);
}

void adcv_keep(int slot) {
    memcpy(kept[slot & 1], d.pat, ARC_BYTES);
    adcv_stats.pictures++;
}

void adcv_show(int slot, arc_screen_t *s) {
    memcpy(s->want_pat, kept[slot & 1], ARC_BYTES);
    memset(s->want_col, ADCV_COL, ARC_BYTES);
    s->bands = (1u << (ARC_BYTES / 256)) - 1;
    s->dirty = true;
    arc_screen_done(s);
}

void adcv_pixels(int slot, uint8_t *px) {
    const uint8_t *pat = kept[slot & 1];
    for (int y = 0; y < ARC_H; y++)
        for (int x = 0; x < ARC_W; x++) {
            const unsigned a = (unsigned)(((y >> 3) * 32 + (x >> 3)) * 8 + (y & 7));
            px[y * ARC_W + x] = (pat[a] & (0x80 >> (x & 7))) ? ADCV_FG : ARC_BLACK;
        }
}
