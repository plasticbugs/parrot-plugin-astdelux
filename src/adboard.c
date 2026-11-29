// license:BSD-3-Clause
// copyright-holders:Brad Oliver, Bernd Wiebelt, Allard van der Bas, Aaron Giles
//
// adboard.c -- the Asteroids Deluxe board (adboard.h): MAME 0.288's
// astdelux (src/mame/atari/asteroid.cpp, with machine/er2055.cpp's EAROM
// and asteroid_a.cpp's discrete sound), line for line, on the kit's libs.
// From the kit's proof board, lib/m6502/proof/astdelux.c, which matches
// MAME instruction for instruction, sample for sample and vector for
// vector. What changed: the compares are test/adhost.c's (it includes this
// file with the AD_TRACE, AD_TAP and AD_VBLANK hooks), the ROMs are two
// arrays of the sizes they are, the samples go to a ring for the lists,
// the watchdog resets the board as MAME's does, and the EAROM counts its
// writes so the plugin knows when to save it.
//
// The machine: a 6502 at 1.512 MHz and a POKEY at the same clock on
// lib/sched, in MAME's device order; the NMI at 12.096 MHz / 4096 / 12
// (four a frame); the watchdog; the DVG's two timers; the screen's VBLANK
// and scanline 0 and the sound manager's 50 Hz update, which end
// timeslices in MAME and so decide where the POKEY is when the game reads
// RANDOM. The game's two wait loops are skipped (m6502_idle_skip), to the
// same cycle, unless AD_NO_IDLE.
#include "adboard.h"

#include <string.h>

#ifndef DISCRETE_FLOAT
#define DISCRETE_FLOAT                  // the M33 has no double FPU (lib/discrete/README.md)
#endif
#include "avgdvg/avgdvg.h"
#include "m6502/m6502.h"
#include "pokey/pokey.h"
#include "sched/sched.h"

#include "adsnd.h"

// the test's hooks (test/adhost.c)
#ifndef AD_TRACE
#define AD_TRACE(c) ((void)0)
#endif
#ifndef AD_TAP
#define AD_TAP(name, a, v) ((void)0)
#endif
#ifndef AD_VBLANK
#define AD_VBLANK() ((void)0)
#endif
#ifndef AD_GAIN
#define AD_GAIN 1.9f                    // MAME's mix to int16: -23.3 dBFS rms in play through the real kernel (tools/loudness.sh)
#endif

// ---- the board ------------------------------------------------------------------------------
uint8_t ad_rom6[0x2000], ad_vrom[0x1000], ad_prom[256];
uint8_t ad_earom[64];
uint8_t ad_in0, ad_in1, ad_dsw1 = 0x00, ad_dsw2 = 0xfd;   // MAME's defaults (2-4 lives, 1 coin 1 play)
uint32_t ad_frames, ad_resets, ad_earom_writes;
static uint8_t ram[0x200], sram[2][0x100], vram[0x800];
static uint8_t earom_addr, earom_data, earom_ctl;
static uint8_t latch259;                    // the LS259's outputs
static m6502_t cpu;
static pokey_t pk;
static avgdvg_t vg;
static int t_nmi, t_wd, t_vbl, t_scan0, t_snd, t_vgrun, t_vghalt;
static int watchdog_fired;

// the machine's times (MAME's from_hz, as attoseconds)
#define NMI_PERIOD ((sched_time_t)SCHED_HZ(12096000.0 / 4096 / 12))        // 246.09375 Hz
#define WD_PERIOD ((sched_time_t)SCHED_HZ(12096000.0 / 4096 / 256))
#define FRAME_PERIOD ((sched_time_t)SCHED_HZ(12096000.0 / 4096 / 12 / 4))  // the screen's refresh
#define SND_PERIOD (SCHED_SEC / 50)                        // the sound manager's update

static uint8_t bus_rd(uint16_t a);
static void bus_wr(uint16_t a, uint8_t v);
// The game's two wait loops, a third of its instructions: BIT $2002; BMI
// at $6014 waits for the DVG to halt, LSR $75; BCC at $601C for the NMI to
// set $75. $2002 is the DVG's done bit, which only its halt timer changes,
// so both can be skipped (m6502_wait_loop), to the same cycle.
#ifdef AD_NO_IDLE
static const int idle_on = 0;
#else
static int idle_on = 1;
#endif
static m6502_wait_t wl_dvg, wl_nmi;
static int wl_dvg_turn, wl_nmi_turn;
static void board_idle(m6502_t *c);

// the program's ROM and the zero page first, inline: most of the reads
static inline uint8_t cpu_rd(uint16_t a) {
    if ((a & 0x7fff) >= 0x6000) return ad_rom6[a & 0x1fff];
    if ((a & 0x7fff) < 0x0200) return ram[a & 0x1ff];
    return bus_rd(a);
}
static inline void cpu_wr(uint16_t a, uint8_t v) {
    if ((a & 0x7fff) < 0x0200) ram[a & 0x1ff] = v;
    else bus_wr(a, v);
}
#define M6502_RD(a) cpu_rd(a)
#define M6502_WR(a, v) cpu_wr(a, v)
#define M6502_IDLE(c) do { if (idle_on) board_idle(c); } while (0)
#define M6502_TRACE(c) AD_TRACE(c)
#include "m6502/m6502.c"

static void board_idle(m6502_t *c) {
    if (c->npc == 0x6014) {
        if (m6502_wait_taken(&wl_dvg, c, bus_rd(0x2002))) m6502_idle_skip(c, wl_dvg_turn);
    } else if (c->npc == 0x601C) {
        if (m6502_wait_taken(&wl_nmi, c, ram[0x75])) m6502_idle_skip(c, wl_nmi_turn);
    }
}

#define SCHED_CPUS 2
#define SCHED_RUN(d, n) ((d) == 0 ? m6502_run(&cpu, (n)) : pokey_run(&pk, (n)))
#define SCHED_ABORT(d) ((d) == 0 ? m6502_abort(&cpu) : pokey_abort(&pk))
#define SCHED_DONE(d) ((d) == 0 ? m6502_done(&cpu) : pokey_done(&pk))
#include "sched/sched.c"

uint64_t ad_now(void) { return sched_ticks(sched_now(), AD_CONSOLE_HZ); }

// ---- the cart's sound -----------------------------------------------------------------
// The proof board's: 100 samples a list, AD_PCM_N in AD_PCM_PERIOD_T of the
// console's cycles (about 5,930.6 a second). Each is the mean of the
// POKEY's RC output over its clocks (pokey_rcf), plus the mean of the
// discrete graph's samples in its time, at MAME's 48 kHz, less the POKEY's
// resting level (the DAC rests at 0).
#define CART_BIN_D ((uint64_t)AD_PCM_N * AD_CONSOLE_HZ)   // a cart sample is AD_PCM_PERIOD_T / CART_BIN_D seconds
#define DISC_RATE 48000u                    // MAME's machine().sample_rate()
#define PCM_RING 512u                       // more than a list's samples, twice

// the first of a source's ticks in each cart sample: ceil(b * k / CART_BIN_D)
// for b = 0, 1, 2 ..., where the source has k / AD_PCM_PERIOD_T ticks a
// second; a step at a time, with no 64-bit division
typedef struct { uint64_t q, kq; uint32_t r, kr; } edge_t;
static void edge_init(edge_t *e, uint64_t k) { e->q = 0; e->r = 0; e->kq = k / CART_BIN_D; e->kr = (uint32_t)(k % CART_BIN_D); }
static uint64_t edge_next(edge_t *e) {
    e->q += e->kq;
    e->r += e->kr;
    if (e->r >= CART_BIN_D) { e->r -= (uint32_t)CART_BIN_D; e->q++; }
    return e->q + (e->r != 0);
}

static pokey_rcf_t rcf;
static float pk_rest;                       // the POKEY's output with every volume 0
static float pcm_pk[PCM_RING], pcm_ds[PCM_RING];
static int16_t pcm_out[PCM_RING];
static uint64_t pk_bin, pk_at, pk_lo, pk_hi, pcm_done, pcm_taken;
static float pk_sum;
static edge_t pk_edges;
static void cart_pokey_to(uint64_t c) {     // the POKEY's part, up to clock c
    while (c >= pk_hi) {
        const uint32_t n = (uint32_t)(pk_hi - pk_at);
        if (n) pk_sum += pokey_rcf_mean(&rcf, n) * (float)n;
        pcm_pk[pk_bin % PCM_RING] = pk_sum / (float)(pk_hi - pk_lo) - pk_rest;
        pk_sum = 0;
        pk_bin++;
        pk_at = pk_lo = pk_hi;
        pk_hi = edge_next(&pk_edges);
    }
    if (c > pk_at) {
        const uint32_t n = (uint32_t)(c - pk_at);
        pk_sum += pokey_rcf_mean(&rcf, n) * (float)n;
        pk_at = c;
    }
}
static ad_snd_t dc;                         // the discrete graph
static uint64_t dc_made, dc_bin, dc_lo, dc_hi;
static float dc_sum;
static edge_t dc_edges;
static void cart_disc_to_now(void) {        // the discrete graph's part, through now (as MAME's stream update)
    const uint64_t idx = sched_ticks(sched_now(), DISC_RATE);
    while (dc_made <= idx) {
        dc_sum += (float)ad_snd_sample(&dc);
        if (++dc_made == dc_hi) {           // the cart sample's last
            pcm_ds[dc_bin % PCM_RING] = dc_sum / (float)(dc_hi - dc_lo);
            dc_sum = 0;
            dc_bin++;
            dc_lo = dc_hi;
            dc_hi = edge_next(&dc_edges);
        }
    }
}
// the samples both parts have, as int16, into the ring, through a 5 Hz
// high-pass: an amplifier's coupling capacitor, which MAME leaves out.
// The game's explosions and thrust go one way from silence, so without it
// they use half the DAC and clip. (lib/ay8910's aycart has one at 15 Hz;
// at 5 Hz the samples stay closer to MAME's: correlation 0.987 against
// 0.970 over test/ad/adcompare.sh's 3000 frames, 0.09% at the int16 ends.)
#ifndef AD_HP_HZ
#define AD_HP_HZ 5.0f                   // (0: none, for a test)
#endif
#define HP_K (1.0f / (1.0f + 6.2831853f * AD_HP_HZ * AD_PCM_PERIOD_T / (AD_PCM_N * (float)AD_CONSOLE_HZ)))
static float hp_x, hp_y;
static void cart_pcm_flush(void) {
    const uint64_t ready = pk_bin < dc_bin ? pk_bin : dc_bin;
    for (; pcm_done < ready; pcm_done++) {
        const float x = pcm_pk[pcm_done % PCM_RING] + pcm_ds[pcm_done % PCM_RING];
        hp_y = HP_K * (hp_y + x - hp_x);
        hp_x = x;
        const float v = hp_y * (AD_GAIN * 32767.0f);
        pcm_out[pcm_done % PCM_RING] = (int16_t)(v > 32767.0f ? 32767 : v < -32768.0f ? -32768 : (int)v);
        if (pcm_done - pcm_taken >= PCM_RING) pcm_taken++;   // (nobody took them: the oldest go)
    }
}
static void cart_sound_reset(void) {
    pokey_rcf_t r = rcf;
    pokey_rcf_set(&r, 0);
    pk_rest = r.v0;
    pk_bin = pk_at = pk_lo = pcm_done = pcm_taken = 0;
    pk_sum = 0;
    hp_x = hp_y = 0;
    edge_init(&pk_edges, (uint64_t)AD_CPU_HZ * AD_PCM_PERIOD_T);
    pk_hi = edge_next(&pk_edges);
    ad_snd_reset(&dc, DISC_RATE);
    dc_made = dc_bin = dc_lo = 0;
    dc_sum = 0;
    edge_init(&dc_edges, (uint64_t)DISC_RATE * AD_PCM_PERIOD_T);
    dc_hi = edge_next(&dc_edges);
}
int ad_samples_ready(void) { return (int)(pcm_done - pcm_taken); }
int ad_samples(int16_t *dst, int n) {
    int k = 0;
    for (; k < n && pcm_taken < pcm_done; k++, pcm_taken++) dst[k] = pcm_out[pcm_taken % PCM_RING];
    return k;
}

// the board's writes to the graph: each brings the samples up to now first
// (only if it changes something, as MAME's inputs do)
static void snd_explode(uint8_t v) {
    if (!ad_snd_explode_changes(&dc, v)) return;
    cart_disc_to_now();
    ad_snd_explode(&dc, v);
}
static void snd_noise_reset(void) {
    if (dc.pulse == 0) return;
    cart_disc_to_now();
    ad_snd_noise_reset(&dc);
}
static void snd_thrust(int on) {
    cart_disc_to_now();
    ad_snd_thrust(&dc, on);
}
static void pokey_out(pokey_t *p, uint32_t raw) {
    cart_pokey_to(p->clocks);
    pokey_rcf_set(&rcf, raw);
}

// ---- the DVG ------------------------------------------------------------------------
// Each point's place in the DVG's program, for the picture (ad_point_from):
// at each of the DVG's reads, the points its last instruction added get its
// state then, the subroutine depth and the global scale. Points go out in
// the order they came, two calls each (vg_flush), at the next go.
uint8_t ad_point_from;
uint16_t ad_point_sub;
static uint8_t point_from[AVGDVG_MAXVECT];
static uint16_t point_sub[AVGDVG_MAXVECT];
static int from_n, point_calls;
static uint8_t vec_rd(avgdvg_t *v, uint32_t a) {
    if (v->nvect < from_n) from_n = 0;
    const uint8_t f = (uint8_t)(v->sp << 4 | (v->scale & 15));
    while (from_n < v->nvect) {
        point_from[from_n] = f;
        point_sub[from_n++] = v->pc;
    }
    return bus_rd((uint16_t)a);
}
static void vg_timer(avgdvg_t *v, int which, int64_t delay, int param) {
    (void)v;
    sched_timer_adjust(which ? t_vghalt : t_vgrun, delay, param, SCHED_NEVER);
}
static void vg_point(avgdvg_t *v, int x, int y, uint32_t color, int intensity) {
    (void)v;
    const int k = point_calls++ >> 1;
    ad_point_from = k < AVGDVG_MAXVECT ? point_from[k] : 0;
    ad_point_sub = k < AVGDVG_MAXVECT ? point_sub[k] : 0;
    ad_point(x, y, color, intensity);
}
static void vg_clear(avgdvg_t *v) {
    (void)v;
    ad_clear();
}
static void vgrun_cb(int param) {
    (void)param;
    avgdvg_run_timer(&vg);
}
static void vghalt_cb(int param) { avgdvg_halt_timer(&vg, param); }

// ---- the EAROM (ER2055), as MAME's er2055.cpp --------------------------------------
enum { ER_CK = 1, ER_C1 = 2, ER_C2 = 4, ER_CS1 = 8, ER_CS2 = 16 };
static void er_update(void) {
    switch (earom_ctl & (ER_C1 | ER_C2)) {
    case 0: ad_earom[earom_addr] &= earom_data; ad_earom_writes++; break;    // write
    case ER_C2: ad_earom[earom_addr] = 0xff; ad_earom_writes++; break;      // erase
    }
}
static void er_set_control(int cs1, int cs2, int c1, int c2) {
    uint8_t old = earom_ctl;
    earom_ctl = (uint8_t)((old & ER_CK) | (c1 ? ER_C1 : 0) | (c2 ? ER_C2 : 0) | (cs1 ? ER_CS1 : 0) | (cs2 ? ER_CS2 : 0));
    if ((earom_ctl & (ER_CS1 | ER_CS2)) != (ER_CS1 | ER_CS2) || earom_ctl == old) return;
    er_update();
}
static void er_set_clk(int state) {
    uint8_t old = earom_ctl;
    if (state) earom_ctl |= ER_CK;
    else earom_ctl &= (uint8_t)~ER_CK;
    if ((earom_ctl & (ER_CS1 | ER_CS2)) == (ER_CS1 | ER_CS2) && earom_ctl != old && !state) {
        if (earom_ctl & ER_C1) earom_data = ad_earom[earom_addr];
        er_update();
    }
}
static void earom_control_w(uint8_t d) {
    // CK = DB0, C1 = /DB2, C2 = DB1, CS1 = DB3, /CS2 = GND
    er_set_control((d >> 3) & 1, 1, !((d >> 2) & 1), (d >> 1) & 1);
    er_set_clk(d & 1);
}

// ---- the bus ---------------------------------------------------------------------------
static uint8_t bus_rd(uint16_t a) {
    a &= 0x7fff;
    if (a < 0x0200) return ram[a];
    if (a < 0x0400) return sram[((a >> 8) & 1) ^ ((latch259 >> 4) & 1)][a & 0xff];
    if (a >= 0x4000 && a < 0x4800) return vram[a & 0x7ff];
    if (a >= 0x4800 && a < 0x5800) return ad_vrom[a - 0x4800];
    if (a >= 0x6000) return ad_rom6[a & 0x1fff];
    if (a >= 0x2000 && a < 0x2008) {
        // IN0: bit 1 the 3 kHz clock (total_cycles & 0x100), bit 2 the DVG's halt (active low)
        uint8_t port = (uint8_t)((ad_in0 & 0xf9) | ((m6502_total(&cpu) & 0x100) ? 0x02 : 0) | (avgdvg_done(&vg) ? 0 : 0x04));
        return (port & (1 << (a & 7))) ? 0x80 : 0x7f;
    }
    if (a >= 0x2400 && a < 0x2408) return (ad_in1 & (1 << (a & 7))) ? 0x80 : 0x7f;
    if (a >= 0x2800 && a < 0x2804) {            // DSW1 through the 74153
        int s = a & 3;
        return (uint8_t)(0xfc | (((ad_dsw1 >> (7 - 2 * s)) & 1) << 1) | ((ad_dsw1 >> (6 - 2 * s)) & 1));
    }
    if (a >= 0x2c00 && a < 0x2c10) return pokey_read(&pk, a & 15);
    if (a >= 0x2c40 && a < 0x2c80) return earom_data;
    return 0;                                   // unmapped
}
static void bus_wr(uint16_t a, uint8_t v) {
    a &= 0x7fff;
    if (a < 0x0200) { ram[a] = v; return; }
    if (a < 0x0400) { sram[((a >> 8) & 1) ^ ((latch259 >> 4) & 1)][a & 0xff] = v; return; }
    if (a >= 0x4000 && a < 0x4800) { vram[a & 0x7ff] = v; return; }
    if (a >= 0x2c00 && a < 0x2c10) { AD_TAP("pokey", a, v); pokey_write(&pk, a & 15, v); return; }
    switch (a) {
    case 0x3000:                                // the DVG's go: the last run's points, then the next run
        AD_TAP("dvg", a, v);
        point_calls = 0;
        avgdvg_go(&vg);
        ad_picture();
        return;
    case 0x3400: sched_timer_adjust(t_wd, WD_PERIOD, 0, SCHED_NEVER); return;
    case 0x3600: AD_TAP("explode", a, v); snd_explode(v); return;
    case 0x3a00: AD_TAP("earom", a, v); earom_control_w(v); return;
    case 0x3e00: AD_TAP("noise", a, v); snd_noise_reset(); return;
    }
    if (a >= 0x3200 && a < 0x3240) { earom_addr = a & 0x3f; earom_data = v; return; }
    if (a >= 0x3c00 && a < 0x3c08) {
        AD_TAP("latch", a, v);
        const uint8_t old = latch259;
        if (v & 0x80) latch259 |= (uint8_t)(1 << (a & 7));
        else latch259 &= (uint8_t)~(1 << (a & 7));
        if ((old ^ latch259) & 0x08) snd_thrust(latch259 >> 3 & 1);   // Q3: THRUST_EN
        return;
    }
}

// ---- the timers --------------------------------------------------------------------------
static void nmi_set(int state) { m6502_set_nmi(&cpu, state); }
static void nmi_cb(int param) {
    (void)param;
    if (!(ad_in0 & AD_IN0_TEST)) {              // (not with the self-test switch on)
        sched_set_input(0, SCHED_ASSERT_LINE);
        sched_set_input(0, SCHED_CLEAR_LINE);
    }
}
static void wd_cb(int param) {
    (void)param;
    watchdog_fired = 1;
}
static void scan0_cb(int param) { (void)param; }
static void snd_cb(int param) { (void)param; }
static void pokey_sync_cb(int param) { pokey_synced(&pk, param >> 16, param & 0xffff); }
static void pokey_sync(pokey_t *p, int what, int param) {
    (void)p;
    sched_synchronize(pokey_sync_cb, (what << 16) | (param & 0xffff));
}
static uint8_t pokey_allpot(pokey_t *p) { (void)p; return ad_dsw2; }

static void frame_cb(int param) {
    (void)param;
    ad_frames++;
    cart_pokey_to(pk.clocks);
    cart_disc_to_now();
    cart_pcm_flush();
    AD_VBLANK();
}

static void board_reset(void) {
    // the devices' resets in MAME's order, then the driver's machine_reset
    sched_reset_cpu(0);
    m6502_reset(&cpu);
    sched_timer_adjust(t_nmi, NMI_PERIOD, 0, NMI_PERIOD);
    sched_timer_adjust(t_wd, WD_PERIOD, 0, SCHED_NEVER);
    sched_reset_cpu(1);
    pokey_reset(&pk);
    avgdvg_reset(&vg);
    earom_control_w(0);
    latch259 = 0;
}

// power on: MAME's device order (the CPU, then the POKEY), the timers, the reset
void ad_power_on(void) {
    // the wait loops, if this is the ROM they're in
    wl_dvg_turn = m6502_wait_loop(&ad_rom6[0x0014], 0x6014, &wl_dvg);
    wl_nmi_turn = m6502_wait_loop(&ad_rom6[0x001C], 0x601C, &wl_nmi);
    if (wl_dvg.addr != 0x2002 || wl_nmi.addr != 0x75) wl_dvg_turn = wl_nmi_turn = 0;
#ifndef AD_NO_IDLE
    idle_on = wl_dvg_turn && wl_nmi_turn;
#endif
    memset(ram, 0, sizeof ram);
    memset(sram, 0, sizeof sram);
    memset(vram, 0, sizeof vram);
    earom_addr = earom_data = earom_ctl = 0;
    ad_frames = ad_resets = ad_earom_writes = 0;
    watchdog_fired = 0;
    pokey_rcf_init(&rcf, 10000.0f, 0.015e-6f, 5.0f, AD_CPU_HZ);
    sched_init();
    sched_cpu(0, AD_CPU_HZ, 1, 1);
    sched_cpu(1, AD_CPU_HZ, 1, 1);
    sched_line(0, 0, SCHED_LINE_NORMAL, 0, nmi_set);
    m6502_init(&cpu);
    pokey_init(&pk);
    pk.sync = pokey_sync;
    pk.allpot_r = pokey_allpot;
    pk.out = pokey_out;
    avgdvg_init(&vg, AVGDVG_DVG, ad_prom);
    vg.rd = vec_rd;
    vg.membase = 0x4000;
    vg.timer = vg_timer;
    vg.add_point = vg_point;
    vg.clear_list = vg_clear;
    avgdvg_screen(&vg, 522, 1566, 394, 1182);
    // the timers (allocated as MAME's devices allocate theirs)
    t_snd = sched_timer_alloc(snd_cb);
    t_nmi = sched_timer_alloc(nmi_cb);
    t_wd = sched_timer_alloc(wd_cb);
    t_vbl = sched_timer_alloc(frame_cb);
    t_scan0 = sched_timer_alloc(scan0_cb);
    t_vgrun = sched_timer_alloc(vgrun_cb);
    t_vghalt = sched_timer_alloc(vghalt_cb);
    sched_timer_adjust(t_snd, SND_PERIOD, 0, SND_PERIOD);
    // the screen: VBLANK at each frame's start, scanline 0 at 283 scanlines before it
    const sched_time_t scantime = FRAME_PERIOD / 300;
    sched_timer_adjust(t_vbl, FRAME_PERIOD, 0, FRAME_PERIOD);
    sched_timer_adjust(t_scan0, FRAME_PERIOD - 283 * scantime, 0, FRAME_PERIOD);
    cart_sound_reset();
    board_reset();
}

// Run to t of the console's cycles from power on (between timeslices: the
// board is the same wherever the runs stop), then bring the samples up to
// then. The watchdog resets the board, as MAME's does. (t as a time once,
// as lib/sched's sched_run_to does it, not sched_ticks at each timeslice:
// its 64-bit divisions are slow on the cart)
void ad_run_to(uint64_t t) {
    const uint64_t q = (uint64_t)SCHED_SEC / AD_CONSOLE_HZ, r = (uint64_t)SCHED_SEC % AD_CONSOLE_HZ;
    const uint64_t sec = t / AD_CONSOLE_HZ, rem = t % AD_CONSOLE_HZ;
    const sched_time_t thr = (sched_time_t)(rem * q + (rem * r + AD_CONSOLE_HZ - 1) / AD_CONSOLE_HZ);
    for (;;) {
        const int64_t ds = (int64_t)sec - (int64_t)sched_epoch();
        if (ds < 0 || (ds <= 8 && sched_base() >= ds * SCHED_SEC + thr)) break;
        sched_timeslice();
        if (watchdog_fired) {
            watchdog_fired = 0;
            ad_resets++;
            board_reset();
        }
    }
    cart_pokey_to(pk.clocks);
    cart_disc_to_now();
    cart_pcm_flush();
}
