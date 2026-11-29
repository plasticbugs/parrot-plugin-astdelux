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
static int lastx, lasty;                // the last point, in MAME's units (16.16)

void adcv_init(void) {
    vgdraw_init(&d, 1045, 789);
    memset(d.col, ADCV_COL, sizeof d.col);
    kx = ((int64_t)ADCV_W << 40) / ((int64_t)1045 << 16);
    ky = ((int64_t)ADCV_H << 40) / ((int64_t)789 << 16);
    memset(kept, 0, sizeof kept);
    memset(&adcv_stats, 0, sizeof adcv_stats);
}

static int map_x(int x) { return ADCV_X0 + (int)(((int64_t)x * kx) >> 40); }
static int map_y(int y) { return ADCV_Y0 + (int)(((int64_t)y * ky) >> 40); }

// A line of no length is a dot (the shots, and the pieces of a ship that
// blows up): 2 x 2 pixels here, as a single pixel is hard to see on a TV
// and the arcade's are its brightest points.
static void line(int x0, int y0, int x1, int y1) {
    if (x0 == x1 && y0 == y1) {
        adcv_stats.dots++;
        vgdraw_line(&d, x0, y0, x0 + 1, y0, ADCV_COL);
        vgdraw_line(&d, x0, y0 + 1, x0 + 1, y0 + 1, ADCV_COL);
    } else {
        vgdraw_line(&d, x0, y0, x1, y1, ADCV_COL);
    }
}

// The small text (the copyright, BONUS AT and the high score at the top)
// is 3 or 4 pixels high at this size, too small to read on a TV, so each
// piece of it is drawn ADCV_TEXT_K times its size about its middle: its
// lines are held until the piece ends (a point that isn't small text, or
// one far from the piece's lines), then drawn.
#define ADCV_TEXT_K 2
#define TEXT_MAX 400
#define TEXT_GAP_X (40 << 16)               // MAME's units (16.16) between two pieces
#define TEXT_GAP_Y (16 << 16)
static struct { int x0, y0, x1, y1; } tl[TEXT_MAX];
static int tn, tx0, tx1, ty0, ty1;          // the lines held, and their extent

// (kept inside the screen: the copyright is at its bottom edge)
static int text_shift(int lo, int hi, int top) {
    return lo < 0 ? -lo : hi > top ? top - hi : 0;
}
static void text_flush(void) {
    if (!tn) return;
    int cx = tx0 / 2 + tx1 / 2, cy = ty0 / 2 + ty1 / 2;
    const int k = ADCV_TEXT_K - 1;
    const int sx = text_shift(tx0 - (cx - tx0) * k, tx1 + (tx1 - cx) * k, (1045 - 1) << 16);
    const int sy = text_shift(ty0 - (cy - ty0) * k, ty1 + (ty1 - cy) * k, (789 - 1) << 16);
    for (int i = 0; i < tn; i++)
        line(map_x(cx + sx + (tl[i].x0 - cx) * ADCV_TEXT_K), map_y(cy + sy + (tl[i].y0 - cy) * ADCV_TEXT_K),
             map_x(cx + sx + (tl[i].x1 - cx) * ADCV_TEXT_K), map_y(cy + sy + (tl[i].y1 - cy) * ADCV_TEXT_K));
    adcv_stats.text_lines += (uint32_t)tn;
    tn = 0;
}
static void text_line(int x0, int y0, int x1, int y1) {
    const int lx = x0 < x1 ? x0 : x1, hx = x0 < x1 ? x1 : x0, ly = y0 < y1 ? y0 : y1, hy = y0 < y1 ? y1 : y0;
    if (tn && (lx > tx1 + TEXT_GAP_X || hx < tx0 - TEXT_GAP_X || ly > ty1 + TEXT_GAP_Y || hy < ty0 - TEXT_GAP_Y))
        text_flush();
    if (tn == TEXT_MAX) text_flush();
    if (!tn) {
        tx0 = lx; tx1 = hx; ty0 = ly; ty1 = hy;
    } else {
        if (lx < tx0) tx0 = lx;
        if (hx > tx1) tx1 = hx;
        if (ly < ty0) ty0 = ly;
        if (hy > ty1) ty1 = hy;
    }
    tl[tn].x0 = x0; tl[tn].y0 = y0; tl[tn].x1 = x1; tl[tn].y1 = y1;
    tn++;
}

// MAME's vector device: a line from each point to the next one whose
// intensity isn't 0.
void adcv_point(int x, int y, uint32_t rgb, int intensity, bool small_text) {
    (void)rgb;
    if (intensity > 0) {
        adcv_stats.points_z[(intensity >> 4) & 15]++;
        if (small_text) {
            text_line(lastx, lasty, x, y);
        } else {
            text_flush();
            line(map_x(lastx), map_y(lasty), map_x(x), map_y(y));
        }
    }
    lastx = x;
    lasty = y;
}

void adcv_clear(void) {
    tn = 0;
    adcv_stats.lines = d.lines;
    if (d.lines > adcv_stats.most_lines) adcv_stats.most_lines = d.lines;
    adcv_stats.dots = 0;
    vgdraw_clear(&d);
}

void adcv_keep(int slot) {
    text_flush();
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
