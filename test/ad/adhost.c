// license:BSD-3-Clause
// copyright-holders:Brad Oliver, Bernd Wiebelt, Allard van der Bas, Aaron Giles
//
// adhost.c -- the plugin's board (src/adboard.c) and picture (src/adcv.c)
// on the Mac, beside MAME 0.288's astdelux (adcompare.sh). Not part of the
// plugin. It includes the board with the kit's mame-compare hooks:
//
//   adhost -roms astdelux.zip [-frames N] [-script FILE]
//          [-trace FILE]       MAME's debugger trace (trace.lua's lines: A X Y
//                              P SP totalcycles), compared as it comes; needs
//                              the build without the idle skip (-DAD_NO_IDLE)
//          [-dump FILE] [-taps FILE]   mame_compare.h's records (astdelux.desc)
//          [-pcm FILE]         the cart's samples (int16, 100 a list)
//          [-pix FILE] [-pixevery N]   the plugin's picture at those frames
//                              (mc_pix, RGB), the one MAME's screen shows then
//          [-earom FILE]       the EAROM's 64 bytes at power on
//          [-stats]            what the picture has: lines, dots, brightness
//          [-speed]            time the run
//          [-dsw A B]          the DIP switches, DSW1 and DSW2 in hex as MAME's
//                              ports read them (MAME's defaults: 00 fd);
//                              adcompare.sh gives MAME the same through a
//                              cfg file
//
// The ROMs are read from the zip with unzip, never kept.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "mame_compare.h"

static void trace_insn(void *c);
static int tracing;
static uint32_t frames = 600;   // MAME stops at this frame's end: nothing after it is compared
static void tap(const char *name, uint16_t a, uint8_t v);
static void vblank(void);
#define AD_TRACE(c) do { if (tracing) trace_insn(c); } while (0)
#define AD_TAP(name, a, v) tap(name, a, v)
#define AD_VBLANK() vblank()
#include "../../src/adboard.c"
#include "../../src/adcv.c"
#include "lib/tms9918_rgb.h"

// ---- the picture ----------------------------------------------------------------------
static int slot;                            // the last picture kept
void ad_point(int x, int y, uint32_t color, int intensity) { adcv_point(x, y, color, intensity, ad_point_small_text()); }
void ad_clear(void) { adcv_clear(); }
void ad_picture(void) {
    slot ^= 1;
    adcv_keep(slot);
}

// ---- the trace -------------------------------------------------------------------------
static FILE *trace_in, *dump_out, *taps_out, *pix_out;
static uint64_t insns, frames_marked;
static int failed;
static int mame_line(char *buf, size_t n) {         // MAME's next line that counts
    while (fgets(buf, (int)n, trace_in)) {
        if (buf[0] == '\n' || buf[0] == '\r' || strstr(buf, "(interrupted at") || strstr(buf, "(loops for")) continue;
        return 1;
    }
    return 0;
}
static void trace_check(const char *mine) {
    char theirs[512];
    if (failed) return;
    if (!mame_line(theirs, sizeof theirs)) {
        printf("trace: MAME's trace ended after %llu instructions (mine: %s)\n", (unsigned long long)insns, mine);
        failed = 1;
        return;
    }
    char *colon = theirs[0] == '-' ? NULL : strchr(theirs, ':');
    size_t k = colon ? (size_t)(colon - theirs) : strcspn(theirs, "\r\n");
    if (strlen(mine) != k || memcmp(mine, theirs, k)) {
        printf("trace: instruction %llu, frame %u differs\n  MAME: %s  mine: %s\n", (unsigned long long)insns, ad_frames,
               theirs, mine);
        failed = 1;
    }
}
static void trace_insn(void *cv) {
    const m6502_t *c = cv;
    char s[96];
    snprintf(s, sizeof s, "A=%02X X=%02X Y=%02X P=%02X SP=%04X totalcycles=%08X %04X", c->a, c->x, c->y, c->p, c->sp,
             (unsigned)m6502_total(c), c->npc);
    insns++;
    trace_check(s);
}

static void tap(const char *name, uint16_t a, uint8_t v) {
    if (!taps_out || ad_frames >= frames) return;
    mc_tap_at(taps_out, name, ad_frames, a, v, (int64_t)sched_epoch(), sched_now());
}

// ---- each frame ---------------------------------------------------------------------------
static mc_script_t script;
static int script_at, pixevery = 60;
static void dump_frame(void) {
    if (!dump_out || ad_frames > frames) return;
    mc_begin(dump_out, "ADFR", ad_frames);
    for (int a = 0; a < 0x400; a++) mc_u8(dump_out, bus_rd((uint16_t)a));
    mc_bytes(dump_out, vram, sizeof vram);
    mc_u16(dump_out, cpu.npc);
    mc_u8(dump_out, cpu.a);
    mc_u8(dump_out, cpu.x);
    mc_u8(dump_out, cpu.y);
    mc_u8(dump_out, cpu.p);
    mc_u16(dump_out, cpu.sp);
}
static void pix_frame(void) {
    static uint8_t px[256 * 192];
    static uint32_t rgb[256 * 192];
    if (!pix_out || ad_frames % (uint32_t)pixevery) return;
    adcv_pixels(slot, px);
    for (int i = 0; i < 256 * 192; i++) {
        const uint8_t *c = tms9918_rgb[px[i] & 15];
        rgb[i] = (uint32_t)c[0] << 16 | (uint32_t)c[1] << 8 | c[2];
    }
    mc_pix(pix_out, ad_frames, 256, 192, rgb);
}
static void vblank(void) {
    // frame_done: the script's events for this frame, the trace's mark, the record
    for (; script_at < script.n && script.ev[script_at].frame <= ad_frames; script_at++) {
        const mc_event_t *e = &script.ev[script_at];
        if (e->frame != ad_frames) continue;
        if (!strcmp(e->name, "in0")) ad_in0 = (uint8_t)mc_apply(ad_in0, 0x08 | 0x10, e->value);
        else if (!strcmp(e->name, "in1")) ad_in1 = (uint8_t)mc_apply(ad_in1, 0x01 | 0x08 | 0x10 | 0x20 | 0x40 | 0x80, e->value);
    }
    if (tracing && trace_in) {
        char s[40];
        snprintf(s, sizeof s, "-- frame %u", ad_frames);
        trace_check(s);
        frames_marked++;
        if (ad_frames >= frames) tracing = 0;
    }
    dump_frame();
    pix_frame();
}

// ---- the ROMs -------------------------------------------------------------------------------
static int load(const char *zip, const char *name, uint8_t *dst, size_t n) {
    char cmd[1200];
    snprintf(cmd, sizeof cmd, "unzip -p '%s' '%s'", zip, name);
    FILE *f = popen(cmd, "r");
    if (!f) return -1;
    size_t got = fread(dst, 1, n, f);
    pclose(f);
    if (got != n) { fprintf(stderr, "adhost: %s: %zu bytes of %s, not %zu\n", zip, got, name, n); return -1; }
    return 0;
}

int main(int argc, char **argv) {
    const char *zip = NULL, *script_path = NULL, *trace_path = NULL, *dump_path = NULL, *taps_path = NULL,
               *pcm_path = NULL, *pix_path = NULL, *earom_path = NULL;
    int speed = 0, stats = 0;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "-roms") && i + 1 < argc) zip = argv[++i];
        else if (!strcmp(argv[i], "-frames") && i + 1 < argc) frames = (uint32_t)atoi(argv[++i]);
        else if (!strcmp(argv[i], "-script") && i + 1 < argc) script_path = argv[++i];
        else if (!strcmp(argv[i], "-trace") && i + 1 < argc) trace_path = argv[++i];
        else if (!strcmp(argv[i], "-dump") && i + 1 < argc) dump_path = argv[++i];
        else if (!strcmp(argv[i], "-taps") && i + 1 < argc) taps_path = argv[++i];
        else if (!strcmp(argv[i], "-pcm") && i + 1 < argc) pcm_path = argv[++i];
        else if (!strcmp(argv[i], "-pix") && i + 1 < argc) pix_path = argv[++i];
        else if (!strcmp(argv[i], "-pixevery") && i + 1 < argc) pixevery = atoi(argv[++i]);
        else if (!strcmp(argv[i], "-earom") && i + 1 < argc) earom_path = argv[++i];
        else if (!strcmp(argv[i], "-speed")) speed = 1;
        else if (!strcmp(argv[i], "-stats")) stats = 1;
        else if (!strcmp(argv[i], "-dsw") && i + 2 < argc) {
            ad_dsw1 = (uint8_t)strtoul(argv[++i], NULL, 16);
            ad_dsw2 = (uint8_t)strtoul(argv[++i], NULL, 16);
        }
        else { fprintf(stderr, "adhost: what is %s?\n", argv[i]); return 2; }
    }
    if (!zip) { fprintf(stderr, "usage: adhost -roms astdelux.zip [options] (see adhost.c)\n"); return 2; }
    static const struct { const char *name; uint8_t *to; size_t n; } roms[] = {
        { "036430-02.d1", ad_rom6 + 0x0000, 0x800 }, { "036431-02.ef1", ad_rom6 + 0x0800, 0x800 },
        { "036432-02.fh1", ad_rom6 + 0x1000, 0x800 }, { "036433-03.j1", ad_rom6 + 0x1800, 0x800 },
        { "036800-02.r2", ad_vrom + 0x0000, 0x800 }, { "036799-01.np2", ad_vrom + 0x0800, 0x800 },
        { "034602-01.c8", ad_prom, 0x100 },
    };
    for (size_t i = 0; i < sizeof roms / sizeof roms[0]; i++)
        if (load(zip, roms[i].name, roms[i].to, roms[i].n)) return 2;
    if (earom_path) {
        FILE *f = fopen(earom_path, "rb");
        if (!f || fread(ad_earom, 1, 64, f) != 64) { fprintf(stderr, "adhost: %s: not 64 bytes\n", earom_path); return 2; }
        fclose(f);
    }
    if (mc_script_load(script_path, &script) != 0) { perror(script_path); return 2; }
    if (trace_path && !(trace_in = fopen(trace_path, "r"))) { perror(trace_path); return 2; }
    if (dump_path && !(dump_out = fopen(dump_path, "wb"))) { perror(dump_path); return 2; }
    if (taps_path && !(taps_out = fopen(taps_path, "w"))) { perror(taps_path); return 2; }
    if (pix_path && !(pix_out = fopen(pix_path, "wb"))) { perror(pix_path); return 2; }
    FILE *pcm_out = NULL;
    if (pcm_path && !(pcm_out = fopen(pcm_path, "wb"))) { perror(pcm_path); return 2; }
    tracing = trace_in != NULL;
#ifndef AD_NO_IDLE
    if (tracing) { fprintf(stderr, "adhost: -trace needs the build without the idle skip (-DAD_NO_IDLE)\n"); return 2; }
#endif

    adcv_init();
    ad_power_on();
    if (tracing) trace_check("-- frame 0");
    clock_t t0 = clock();
    // a list at a time, as the plugin runs it, taking its 100 samples
    uint64_t list = 0, samples = 0;
    while (ad_frames < frames && !failed) {
        list++;
        ad_run_to(list * AD_PCM_PERIOD_T + 2600);
        int16_t s[AD_PCM_N];
        const int n = ad_samples(s, AD_PCM_N);
        if (n != (int)AD_PCM_N) { printf("adhost: list %llu had %d samples\n", (unsigned long long)list, n); failed = 1; }
        samples += (uint64_t)n;
        if (pcm_out) fwrite(s, 2, (size_t)n, pcm_out);
    }
    double secs = (double)(clock() - t0) / CLOCKS_PER_SEC;
    if (pcm_out) fclose(pcm_out);
    if (dump_out) fclose(dump_out);
    if (taps_out) fclose(taps_out);
    if (pix_out) fclose(pix_out);
    if (ad_resets) printf("adhost: the watchdog reset the board %u times\n", ad_resets);
    if (trace_in && !failed)
        printf("trace: %llu instructions and %llu frame marks the same as MAME's, frames 1-%u\n",
               (unsigned long long)insns, (unsigned long long)frames_marked, frames);
    if (speed)
        printf("speed: %u frames (%.1f s of the game), %llu lists, in %.2f s on this Mac, %u pictures\n", ad_frames,
               ad_frames / 61.5234375, (unsigned long long)list, secs, adcv_stats.pictures);
    if (stats) {
        printf("stats: %u pictures, most lines %u, %u EAROM writes, %u watchdog resets; points by brightness:", adcv_stats.pictures,
               adcv_stats.most_lines, ad_earom_writes, ad_resets);
        for (int z = 0; z < 16; z++) printf(" %u", adcv_stats.points_z[z]);
        printf("\n");
    }
    if (trace_in) {
        char b[4096];
        if (!failed) while (fread(b, 1, sizeof b, trace_in) > 0) {}
        fclose(trace_in);
    }
    (void)samples;
    return failed ? 1 : 0;
}
