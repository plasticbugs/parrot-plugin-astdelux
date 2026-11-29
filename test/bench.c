// SPDX-License-Identifier: BSD-3-Clause
// Copyright (c) 2026 Parrot Cart
//
// test/bench.c -- the plugin's work for each list, for tools/armcount
// (test/bench.sh): the board run for the list's time, the picture kept at
// each of the DVG's goes and the newest one handed to the screen, the 100
// samples through the DAC, and the list built, as src/main.c's loop does,
// without the console. The ROMs come from the user's zip through
// --load bench_data=ZIP, read as the plugin reads them (arcroms.h). The
// controls play the game: a coin, a start, then turns, thrust, fire and
// the shield, on and on (the pattern of the kit's proof board's script),
// and a second coin and start whenever the game is over.
#include <stdint.h>
#include <string.h>

#include "benchclock.h"

#include "adboard.h"
#include "adcv.h"
#include "adroms.h"
#include "arcade/arcdac.h"
#include "arcade/arclist.h"
#include "arcade/arcroms.h"
#include "arcade/arcrun.h"
#include "arcade/arcscreen.h"

uint8_t bench_data[16384];              // the zip (--load bench_data=astdelux.zip)

static arc_rom_t roms[] = AD_ROMS_INIT;
static uint8_t buf[8192];
static arc_screen_t screen;
static arc_heal_t heal;
static arc_dac_t dac;
static arc_run_t run;
static uint8_t list[0x4000];
static uint32_t lists, bytes_max;

void ad_point(int x, int y, uint32_t color, int intensity) { adcv_point(x, y, color, intensity, ad_point_small_text()); }
void ad_clear(void) { adcv_clear(); }
void ad_picture(void) { adcv_keep(arc_run_vblank(&run, ad_now())); }

// the controls for list f (the proof board's script.txt's pattern, a list a frame)
static void controls(uint32_t f) {
    uint8_t i0 = 0, i1 = 0;
    const uint32_t g = f % 3600;                        // a new coin and start every minute, in case it's over
    if (g >= 150 && g < 156) i1 |= AD_IN1_COIN;
    if (g >= 240 && g < 246) i1 |= AD_IN1_START1;
    if (f >= 330) {
        uint32_t k = (f - 330) % 240;
        if (k < 30) i1 |= AD_IN1_LEFT;
        else if (k >= 60 && k < 76) i1 |= AD_IN1_THRUST;
        else if (k >= 90 && k < 110) i1 |= AD_IN1_RIGHT;
        else if (k >= 150 && k < 162) i1 |= AD_IN1_THRUST | AD_IN1_LEFT;
        if ((f / 3) % 3 == 0 && k < 200) i0 |= AD_IN0_FIRE;
        if (k == 220 && ((f - 330) / 240) % 3 == 2) i0 |= AD_IN0_SHIELD;
    }
    ad_in0 = i0;
    ad_in1 = i1;
}

static void bench_list(void) {
    controls(lists++);
    ad_run_to(arc_run_next(&run));
    const int k = arc_run_picture(&run, arc_heal_busy(&heal, &screen));
    if (k >= 0) adcv_show(k, &screen);
    int16_t s[ARC_PCM_N];
    int n = ad_samples(s, ARC_PCM_N);
    for (; n < ARC_PCM_N; n++) s[n] = n ? s[n - 1] : 0;
    arc_heal_tables(&heal, &screen, 32);
    const size_t len = arc_heal_list(&heal, &screen, list, arc_screen_pcm_list(&screen, list, arc_dac_samples(&dac, s, ARC_PCM_N)));
    if (len > bytes_max) bytes_max = (uint32_t)len;
}

#ifdef BENCH_HOST
#include <stdio.h>
#include <stdlib.h>
void bench_mark(void) {
    static uint32_t limit, t0, pics0, settled0, pat0;
    if (!limit) {
        const char *n = getenv("BENCH_LISTS");
        limit = n && atoi(n) > 0 ? (uint32_t)atoi(n) : 600;
        t0 = bench_us();
    }
    if (getenv("BENCH_EACH") && lists % 60 == 0) {
        printf("list %5u: %2u pictures sent, %2u lists settled, %5u pattern bytes, backlog %4u, %3u lines\n",
               (unsigned)lists, (unsigned)(run.pictures - pics0), (unsigned)(screen.stats.settled - settled0),
               (unsigned)(screen.stats.pat_bytes - pat0), (unsigned)arc_screen_backlog(&screen), (unsigned)adcv_stats.lines);
        pics0 = run.pictures;
        settled0 = screen.stats.settled;
        pat0 = screen.stats.pat_bytes;
    }
    if (lists >= limit) {
        printf("%u lists in %u ms on this computer: %u pictures sent (%.1f a second), %u lists settled, "
               "%u waited, most lines %u, longest list %u bytes, %u frames\n",
               (unsigned)lists, (unsigned)((bench_us() - t0) / 1000), (unsigned)run.pictures,
               run.pictures * 59.3 / lists, (unsigned)screen.stats.settled, (unsigned)run.waited,
               (unsigned)adcv_stats.most_lines, (unsigned)bytes_max, (unsigned)ad_frames);
        exit(0);
    }
}
#else
void __attribute__((noinline)) bench_mark(void) { __asm volatile("" ::: "memory"); }
#endif

int main(void) {
#ifdef BENCH_HOST
    FILE *f = getenv("BENCH_DATA") ? fopen(getenv("BENCH_DATA"), "rb") : NULL;   // (armcount's --load, on the Mac)
    if (!f) { fprintf(stderr, "bench: BENCH_DATA is the zip\n"); return 2; }
    fread(bench_data, 1, sizeof bench_data, f);
    fclose(f);
#endif
    const uint32_t size = arc_zip_size(bench_data, sizeof bench_data);
    if (arc_roms_take_mem(bench_data, size, roms, AD_NROMS, 0, buf, sizeof buf) != ARC_ROMS_ALL(AD_NROMS)) {
#ifdef BENCH_HOST
        fprintf(stderr, "bench: the zip isn't astdelux (rev 3)\n");
#endif
        return 2;
    }
    arc_screen_init(&screen);
    arc_dac_init(&dac);
    adcv_init();
    arc_heal_init(&heal);
    ad_power_on();
    arc_run_start(&run, 0, ARC_CYCLES_Q16(AD_CONSOLE_HZ), 2600, 4);
    for (;;) {
        bench_list();
        bench_mark();
    }
}

#ifndef BENCH_HOST
extern uint32_t __stack_top;
void __attribute__((naked, noreturn)) _start(void) {
    __asm volatile("ldr sp, =__stack_top\n bl main\n b .");
}
void *_sbrk(int n) { (void)n; return (void *)-1; }
#endif
