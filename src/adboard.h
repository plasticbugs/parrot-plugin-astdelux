// license:BSD-3-Clause
// copyright-holders:Brad Oliver, Bernd Wiebelt, Allard van der Bas, Aaron Giles
//
// adboard.h -- the Asteroids Deluxe board (MAME 0.288's astdelux, rev 3:
// src/mame/atari/asteroid.cpp, asteroid_a.cpp, machine/er2055.cpp) on the
// kit's lib/sched, lib/m6502, lib/pokey, lib/avgdvg and lib/discrete. It is
// the kit's proof board (lib/m6502/proof/astdelux.c) made into a part of
// the plugin: the same machine, with the compares moved out to test/ and
// the cart's samples kept in a ring for the lists.
//
// The plugin's side:
//
//   ad_rom6[], ad_vrom[], ad_prom[]    the ROMs, before ad_power_on()
//   ad_earom[]                         the EAROM's 64 bytes (MAME's nvram/astdelux/earom)
//   ad_in0, ad_in1                     the switches, as MAME's IN0 and IN1 (active high)
//   ad_power_on()                      the machine at power on
//   ad_run_to(t)                       run to t of the console's cycles from power on
//   ad_samples(dst, n)                 the cart's samples made so far, at most n
//
// and it gives the board three functions, called while it runs:
// ad_point(), each of the DVG's points (MAME's add_point); ad_clear(), the
// DVG's clear_list (a new picture starts); and ad_picture(), after each
// go, when the points so far are what MAME's screen shows (the DVG hands
// over the last run's points at the next go).
#pragma once
#include <stdbool.h>
#include <stdint.h>

#define AD_CPU_HZ 1512000u              // the 6502 and the POKEY: 12.096 MHz / 8
#define AD_CONSOLE_HZ 3579545u          // the console's Z80, the lists' clock
#define AD_PCM_N 100u                   // the cart's samples a list (lib/arcade's ARC_PCM_N)
#define AD_PCM_PERIOD_T 60359u          // in this many console cycles (ARC_PCM_PERIOD_T)

// IN0's switches (MAME's astdelux ports)
#define AD_IN0_SHIELD 0x08              // "Hyperspace" in MAME: the shield in Deluxe
#define AD_IN0_FIRE 0x10
#define AD_IN0_STEP 0x20                // diagnostic step
#define AD_IN0_TEST 0x80                // the self-test switch
// IN1's
#define AD_IN1_COIN 0x01                // the left coin
#define AD_IN1_START1 0x08
#define AD_IN1_START2 0x10
#define AD_IN1_THRUST 0x20
#define AD_IN1_RIGHT 0x40
#define AD_IN1_LEFT 0x80

extern uint8_t ad_rom6[0x2000];         // $6000-$7FFF: the program
extern uint8_t ad_vrom[0x1000];         // $4800-$57FF: the vector ROM
extern uint8_t ad_prom[256];            // the DVG's state machine
extern uint8_t ad_earom[64];            // the ER2055
extern uint8_t ad_in0, ad_in1, ad_dsw1, ad_dsw2;
extern uint32_t ad_frames;              // the screen's VBLANKs since power on
extern uint32_t ad_resets;              // the watchdog's resets
extern uint32_t ad_earom_writes;        // the EAROM's cells written (erased or written) since power on

void ad_power_on(void);
void ad_run_to(uint64_t console_cycles);
uint64_t ad_now(void);                  // the board's time in the console's cycles
int ad_samples(int16_t *dst, int n);    // takes up to n of the samples ready (int16, about -21 dBFS in play)
int ad_samples_ready(void);

// the plugin's (or the test's)
void ad_point(int x, int y, uint32_t color, int intensity);
// in ad_point: where in the DVG's program the point came from, its
// subroutine depth (high nibble: 0 the main list, 1 or more a character's
// or a shape's subroutine) and the global scale then (low nibble)
extern uint8_t ad_point_from;
extern uint16_t ad_point_sub;           // and the DVG's address then (a word's)
// whether the point is the small text's: drawn by the character
// subroutines (the DVG's words $09C0-$0B7F) at the global scale 0, as the
// copyright, BONUS AT and the high score at the top are
static inline bool ad_point_small_text(void) {
    return (ad_point_from >> 4) != 0 && (ad_point_from & 15) == 0 && ad_point_sub >= 0x09c0 && ad_point_sub < 0x0b80;
}
void ad_clear(void);
void ad_picture(void);
