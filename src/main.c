// SPDX-License-Identifier: BSD-3-Clause
// Copyright (c) 2026 Parrot Cart
//
// Asteroids Deluxe: Atari's Asteroids Deluxe (1980, rev 3) on the
// ColecoVision, from the user's own MAME set on the card (astdelux.zip:
// NEEDS /ARCADE/astdelux.zip, wherever the menu found it, or under an
// older menu /ARCADE, then /ASTDELUX and /ASTDELUX.ZIP).
//
// The board (adboard.c) is MAME 0.288's astdelux on the kit's libs. Each
// TV list runs it for the list's time (lib/arcade's loop), takes the
// list's 100 samples of its POKEY and discrete sound for the three-tone
// DAC, and sends the newest whole vector picture (adcv.c) as a Graphics II
// bitmap, the bytes that changed between the samples. The EAROM (high
// scores) is kept on the card as MAME keeps it, astdelux.nv next to the set.
//
// Keypad 3 (or a USB pad's Home) opens the settings page: the board's DIP
// switches by MAME's names (lib/dips, src/astdelux_dips.h), kept in
// astdelux.dip next to the set. The game reads them as it runs (the
// language at once, the lives and the bonus at each game's start), so a
// change goes into the board's switches and the game carries on.
//
// The note: "ASTDELUX 54/s 0L 9.1ms s0 h1": pictures sent a second, lists
// the console ran again since the start, the slowest list in the last
// second, and the addresses the bus loop refused (cvf_bus_counts).
#include <stdio.h>
#include <string.h>

#include "pico/stdlib.h"

#include "arcade/arcdac.h"
#include "arcade/arclist.h"
#include "arcade/arcroms.h"
#include "arcade/arcrun.h"
#include "arcade/arcscreen.h"
#include "cvdiag.h"
#include "cvframes.h"
#include "cvinput.h"
#include "cvsd.h"
#include "cvusb.h"
#include "font8.h"
#include "gbkernel.h"
#include "handoff.h"

#include "adboard.h"
#include "adcv.h"
#include "adroms.h"
#include "astdelux_dips.h"
#include "dips/dipsarc.h"
#include "dips/dipscard.h"

#define HOME "/ASTDELUX"
#define LEAD 2600                       // the samples' distance behind the board, in the console's cycles

_Static_assert(AD_PCM_N == ARC_PCM_N && AD_PCM_PERIOD_T == ARC_PCM_PERIOD_T && AD_CONSOLE_HZ == ARC_CONSOLE_HZ,
               "the board's samples are lib/arcade's");

static arc_screen_t screen;
static arc_heal_t heal;                 // the lists put right what the console misread (lib/arcade)
static arc_dac_t dac;
static arc_run_t run;
static arc_coin_t coin;
static arc_late_t late;
static uint8_t list[CVF_LIST_MAX];
static fs_t fs;
static uint8_t scratch[8192];           // the zip's pieces (arcroms.h), then a sector
static dips_t dips;                     // the settings page and the board's switches
static int shown = -1;                  // the slot of the last picture the screen was given

// ---- the ROMs: MAME's astdelux (rev 3), by size and CRC-32 --------------------------
static arc_rom_t roms[] = AD_ROMS_INIT;
#define NROMS AD_NROMS
_Static_assert(sizeof roms / sizeof roms[0] == AD_NROMS, "adroms.h");

// ---- the console ---------------------------------------------------------------------
static void tick(void) {
    cvf_task(time_us_32());
    cvusb_task();
}
static void send(size_t n) {
    while (!cvf_publish(list, n)) tick();
    arc_late_published(&late);
    tick();
}

// ---- a page of text, before the game or instead of it ----------------------------------
// The kit's 8x8 font (ASCII 32-95), straight into the screen's bitmap: a
// row of characters is a band of 8 lines.
static void text(int col, int row, const char *s, uint8_t colour) {
    for (; *s && col < 32; s++, col++) {
        const int ch = *s >= 32 && *s < 96 ? *s : '?';
        for (int r = 0; r < 8; r++) {
            uint8_t c[8];
            for (int i = 0; i < 8; i++) c[i] = (font8[ch - 32][r] >> (7 - i) & 1) ? colour : ARC_BLACK;
            arc_screen_span(&screen, (unsigned)(row * 256 + col * 8 + r), c);
        }
    }
    arc_screen_band(&screen, (unsigned)row);
}
static void page(void) {
    static const uint8_t blank[8] = {ARC_BLACK, ARC_BLACK, ARC_BLACK, ARC_BLACK, ARC_BLACK, ARC_BLACK, ARC_BLACK, ARC_BLACK};
    for (unsigned a = 0; a < ARC_BYTES; a++) arc_screen_span(&screen, a, blank);
    text(2, 1, "ASTEROIDS DELUXE", 7);
    text(2, 2, "ATARI 1980, FROM YOUR MAME SET", 5);
    text(2, 15, "STICK      TURN, UP THRUST", 14);
    text(2, 16, "LEFT FIRE  FIRE", 14);
    text(2, 17, "RIGHT FIRE THRUST", 14);
    text(2, 18, "DOWN OR 0  SHIELD", 14);
    text(2, 19, "* OR #     COIN", 14);
    text(2, 20, "1 OR 2     1 OR 2 PLAYERS", 14);
    text(2, 22, "RESET: BACK TO THE MENU", 14);
    arc_screen_done(&screen);
}
// a message instead of the game, sent in plain lists, forever
static void __attribute__((noreturn)) stop(const char *l1, const char *l2, const char *l3, const char *l4,
                                           const char *note) {
    page();
    text(2, 5, l1, 9);
    text(2, 7, l2, 15);
    text(2, 8, l3, 15);
    text(2, 10, l4, 15);
    cvf_note(note);
    uint8_t psg[10];
    const int np = arc_dac_silence(&dac, psg);
    for (;;) send(arc_screen_plain_list(&screen, list, psg, np));
}

// ---- the EAROM: astdelux.nv next to the set, 64 bytes, as MAME's nvram/astdelux/earom ----
static bool earom_ok;                   // the file is open for writing
static uint8_t earom_saved[64];
static uint32_t earom_writes_seen, earom_quiet;

// The set's folder: the folder of the file the menu found, or under an
// older menu the first of arc_roms_need's places that's there (the
// default path's folder, HOME, or the top folder for /ASTDELUX.ZIP)
static const char *set_folder(void) {
    static char folder[FS_LNAME];
    fs_file_t f;
    const char *path = cvsd_need(0, NULL);
    if (!path)
        path = fs_find(&fs, CVPLUGIN_NEED0, &f) == FS_OK && !f.is_dir ? CVPLUGIN_NEED0
               : fs_find(&fs, HOME, &f) == FS_OK && f.is_dir          ? HOME "/"
                                                                       : "/";
    const char *slash = strrchr(path, '/');
    size_t len = slash ? (size_t)(slash - path) : 0;
    if (len >= sizeof folder) len = 0;
    memcpy(folder, path, len);
    folder[len] = 0;
    return len ? folder : "/";
}
static void earom_start(void) {
    static const uint16_t name[11] = {'a', 's', 't', 'd', 'e', 'l', 'u', 'x', '.', 'n', 'v'};
    fs_file_t f;
    bool made;
    fs_set_writer(&fs, cvsd_write);
    if (fs_create(&fs, set_folder(), name, 11, 64, &f, &made) != FS_OK || fs_open(&fs, &f) != FS_OK) return;
    tick();
    if (made) {
        memset(scratch, 0, 512);                        // a new file: MAME's start, all zeros
        if (fs_write_sec(&fs, 0, scratch) != FS_OK) return;
    } else {
        const uint32_t lba = fs_lba(&fs, 0);
        if (!lba || !cvsd_read(lba, scratch)) return;
        memcpy(ad_earom, scratch, 64);
    }
    memcpy(earom_saved, ad_earom, 64);
    earom_ok = true;
}
static void earom_save(void) {
    if (!earom_ok || !memcmp(earom_saved, ad_earom, 64)) return;
    memset(scratch, 0, 512);
    memcpy(scratch, ad_earom, 64);
    if (fs_write_sec(&fs, 0, scratch) == FS_OK) memcpy(earom_saved, ad_earom, 64);
}
// once a list: save once the game has left the EAROM alone for a second
static void earom_step(void) {
    if (ad_earom_writes != earom_writes_seen) {
        earom_writes_seen = ad_earom_writes;
        earom_quiet = 0;
    } else if (earom_quiet < 60 && ++earom_quiet == 60) {
        earom_save();
    }
}

// ---- the controls (references/porting.md, "Arcade games") -------------------------------
// Returns the settings page's keys (lib/dips): keypad 3 or a pad's Home
// opens and closes it, 0 is the factory's settings (and the shield in the
// game), the stick picks and changes, a fire button goes back.
static unsigned controls(void) {
    uint8_t joy, fire, lines;
    cvf_input(&joy, &fire, &lines);                     // low = pressed
    const int key = cvin_decode_key(lines);
    uint32_t dirs = 0, buttons = 0;
    for (int n = 0; n < CVUSB_PAD_MAX; n++) {           // both pads: two people can share the game, a pad each
        gamepad_t p;
        if (cvusb_pad(n, &p)) {
            dirs |= cvusb_pad_dirs(&p);
            buttons |= p.buttons;
        }
    }
    const bool left = !(joy & 8) || (dirs & GP_LEFT);
    const bool right = !(joy & 2) || (dirs & GP_RIGHT);
    const bool thrust = !(joy & 1) || !(fire & 2) || (dirs & GP_UP) || (buttons & GP_EAST);
    const bool shoot = !(fire & 1) || (buttons & GP_SOUTH);
    const bool shield = !(joy & 4) || key == 0 || (dirs & GP_DOWN) ||
                        (buttons & (GP_WEST | GP_NORTH | GP_L | GP_R | GP_ZL | GP_ZR));
    const bool coin_key = key == CVIN_STAR || key == CVIN_HASH || (buttons & GP_MINUS);
    uint8_t in0 = 0, in1 = 0;
    if (shoot) in0 |= AD_IN0_FIRE;
    if (shield) in0 |= AD_IN0_SHIELD;
    if (arc_coin(&coin, coin_key)) in1 |= AD_IN1_COIN;
    if (key == 1 || (buttons & GP_PLUS)) in1 |= AD_IN1_START1;
    if (key == 2) in1 |= AD_IN1_START2;
    if (thrust) in1 |= AD_IN1_THRUST;
    if (left && !right) in1 |= AD_IN1_LEFT;
    if (right && !left) in1 |= AD_IN1_RIGHT;
    ad_in0 = in0;
    ad_in1 = in1;
    const bool up = !(joy & 1) || (dirs & GP_UP), down = !(joy & 4) || (dirs & GP_DOWN);
    const bool fire_any = (fire & 3) != 3 || (buttons & (GP_SOUTH | GP_EAST | GP_WEST | GP_NORTH));
    return dips_keys(up, down, left, right, fire_any, key, -1, buttons & GP_HOME);
}

// ---- the settings page (lib/dips's dips_frame()) -----------------------------------------
// The board stops while it's up (its time is counted in lists); the lists
// are plain ones, the page and silence.
static void page_open(void *ctx) {
    (void)ctx;
    dips_arc_open(&screen);
}

static void page_list(void *ctx) {
    (void)ctx;
    uint8_t psg[10];
    send(dips_arc_list(&dips, &screen, list, psg, arc_dac_silence(&dac, psg)));
}

// the page closed: the switches into the board, which reads them as it
// runs (DIPS_LIVE: astdelux.dip is written already), and either way the
// last picture whole over the page, the board carrying on
static void page_back(void *ctx, bool changed) {
    (void)ctx;
    if (changed) {
        if (!dips.saved) cvf_note("ASTDELUX: settings not saved");
        ad_dsw1 = dips_port(&dips, 0, ad_dsw1);
        ad_dsw2 = dips_port(&dips, 1, ad_dsw2);
    }
    if (shown >= 0) adcv_show(shown, &screen);
    arc_late_start(&late, cvf_frames(), cvf_waiting());
}

static const dips_calls_t page_calls = {page_open, page_list, page_back};

// ---- the board's picture -------------------------------------------------------------
void ad_point(int x, int y, uint32_t color, int intensity) { adcv_point(x, y, color, intensity, ad_point_small_text()); }
void ad_clear(void) { adcv_clear(); }
void ad_picture(void) { adcv_keep(arc_run_vblank(&run, ad_now())); }

int main(void) {
    static const cvf_config_t cfg = {gbkernel_bin, GBKERNEL_BIN_LEN, handoff_bin, HANDOFF_BIN_LEN};
    cvf_start(&cfg);
    cvd_start();
    cvusb_start();
    cvf_note("ASTDELUX");
    arc_screen_init(&screen);
    arc_dac_init(&dac);
    page();
    text(2, 5, "LOADING THE ROMS", 15);

    // the card and the ROMs
    if (!cvsd_card_in() || !cvsd_init() || fs_mount(&fs, cvsd_read) != FS_OK)
        stop("NO CARD", "PUT MAME'S ASTDELUX.ZIP", "IN /ARCADE ON THE CARD", "", "ASTDELUX: no card");
    tick();
    bool menu;
    const uint32_t found =
        arc_roms_need(&fs, 0, CVPLUGIN_NEED0, HOME, HOME ".ZIP", roms, NROMS, scratch, sizeof scratch, tick, &menu);
    if (found != ARC_ROMS_ALL(NROMS)) {
        const char *first;
        const int missing = arc_roms_missing(roms, NROMS, found, &first);
        static char l1[40], l4[40], note[48];
        snprintf(l1, sizeof l1, "%d OF %d ROMS MISSING", missing, NROMS);
        snprintf(l4, sizeof l4, "MISSING: %.19s", first);
        for (char *p = l4; *p; p++)
            if (*p >= 'a' && *p <= 'z') *p = (char)(*p - 32);
        snprintf(note, sizeof note, "ASTDELUX %d missing %s", missing, first);   // (32 characters at most)
        if (menu) {                     // the set the menu gave: it asks for another next time
            cvsd_need_bad(0);
            stop(l1, "THAT ISN'T THE ASTDELUX SET", "PICK IT AGAIN NEXT TIME", l4, note);
        }
        stop(l1, "PUT MAME'S ASTDELUX.ZIP", "IN /ARCADE ON THE CARD", l4, note);
    }
    // the switches: MAME's, or astdelux.dip's next to the set
    const char *folder = set_folder();
    dips_init(&dips, &astdelux_dips);
    if (dips_load(&dips, &fs, folder, scratch)) {
        ad_dsw1 = dips_port(&dips, 0, ad_dsw1);
        ad_dsw2 = dips_port(&dips, 1, ad_dsw2);
    }
    earom_start();
    cvf_on_exit(earom_save);
    tick();

    // the game
    adcv_init();
    arc_heal_init(&heal);
    ad_power_on();
    arc_run_start(&run, 0, ARC_CYCLES_Q16(AD_CONSOLE_HZ), LEAD, 4);
    arc_late_start(&late, cvf_frames(), cvf_waiting());
    uint32_t t_note = time_us_32(), pics = 0, slowest = 0;
    int16_t s[ARC_PCM_N];
    for (;;) {
        const uint32_t t0 = time_us_32();
        const unsigned page = controls();
        if (dips_frame(&dips, page, &fs, folder, scratch, &page_calls, NULL)) {
            ad_run_to(arc_run_next(&run));
            const int k = arc_run_picture(&run, arc_heal_busy(&heal, &screen));
            if (k >= 0) adcv_show(shown = k, &screen);
            int n = ad_samples(s, ARC_PCM_N);
            for (; n < ARC_PCM_N; n++) s[n] = n ? s[n - 1] : 0;     // (never: the board runs LEAD ahead)
            // a byte the console misread is put right: 32 table places sent
            // again, and a register and names in each list (as Dig Dug)
            arc_heal_tables(&heal, &screen, 32);
            const size_t len = arc_heal_list(&heal, &screen, list, arc_screen_pcm_list(&screen, list, arc_dac_samples(&dac, s, ARC_PCM_N)));
            earom_step();
            const uint32_t took = time_us_32() - t0;
            if (took > slowest) slowest = took;
            send(len);
        }
        if (time_us_32() - t_note >= 1000000) {
            uint32_t unsel, early, unhdr;                 // s: looked like a select, h: like the header
            cvf_bus_counts(&unsel, &early, &unhdr);
            (void)early;
            static char note[48];
            // (the menu shows 32 characters of the note. GCC sees that huge numbers would
            // cut it short: they don't come here)
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wformat-truncation"
#endif
            snprintf(note, sizeof note, "ASTDELUX %lu/s %luL %lu.%lums s%lu h%lu", (unsigned long)(run.pictures - pics),
                     (unsigned long)arc_late(&late, cvf_frames(), cvf_waiting()), (unsigned long)(slowest / 1000),
                     (unsigned long)(slowest % 1000 / 100), (unsigned long)unsel, (unsigned long)unhdr);
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC diagnostic pop
#endif
            cvf_note(note);
            pics = run.pictures;
            slowest = 0;
            t_note += 1000000;
        }
    }
}
