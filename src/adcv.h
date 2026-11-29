// SPDX-License-Identifier: BSD-3-Clause
// Copyright (c) 2026 Parrot Cart
//
// adcv.h -- Asteroids Deluxe's vectors on the console: each of the DVG's
// points (in MAME's units) drawn as a line one pixel wide into the TMS9918's
// Graphics II bitmap with lib/avgdvg's vgdraw, a whole picture kept at each
// of the DVG's clear_list, and the newest one handed to lib/arcade's
// screen for the lists to send.
#pragma once
#include <stdbool.h>
#include <stdint.h>

#include "arcade/arcscreen.h"

// the picture's place on the TV: MAME's visible area (1045 x 789 of its
// units) at 240 x 181, in the middle, so the scores at its edges stay
// inside what a TV shows (about 240 of the 256 columns)
#define ADCV_X0 8
#define ADCV_Y0 6
#define ADCV_W 240
#define ADCV_H 181

typedef struct {
    uint32_t pictures;                  // pictures kept
    uint32_t lines;                     // lines in the last one
    uint32_t dots;                      // of them, dots (the shots)
    uint32_t most_lines;
    uint32_t text_lines;                // small text's lines drawn bigger, since the start
    uint32_t points_z[16];              // the points drawn at each brightness (a test's count)
} adcv_stats_t;
extern adcv_stats_t adcv_stats;

void adcv_init(void);
// a point from the DVG (ad_point), and whether it is the small text's
// (ad_point_small_text)
void adcv_point(int x, int y, uint32_t rgb, int intensity, bool small_text);
// a new picture (ad_clear)
void adcv_clear(void);
// the picture as MAME's screen shows it now (ad_picture): keep it in slot 0 or 1
void adcv_keep(int slot);
// the picture kept in slot, as the one the console is to show
void adcv_show(int slot, arc_screen_t *s);
// the picture kept in slot as 256 x 192 TMS9918 colours (a test's preview)
void adcv_pixels(int slot, uint8_t *px);
