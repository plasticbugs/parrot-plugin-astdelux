// astdelux_dips.h -- made by tools/mkdips.py from MAME 0.288's astdelux (Asteroids Deluxe (rev 3)); don't edit.
// Its ports: 0 DSW1, 1 DSW2.
// Command: tools/mkdips.py astdelux --title 'ASTEROIDS DELUXE' --live --hide 'Minimum Plays' --hide 'Right Coin' --hide 'Center Coin' --hide 'Bonus Coins' -o src/astdelux_dips.h
#pragma once
#include "dips/dips.h"

static const dips_switch_t astdelux_dips_sw[] = {
    {"LANGUAGE", 0, 0x03, 0, 4},   // DSW1 Language
    {"LIVES", 0, 0x0c, 4, 4},   // DSW1 Lives
    {"DIFFICULTY", 0, 0x20, 8, 2},   // DSW1 Difficulty
    {"BONUS LIFE", 0, 0xc0, 10, 4},   // DSW1 Bonus Life
    {"COINAGE", 1, 0x03, 14, 4},   // DSW2 Coinage
};

static const dips_option_t astdelux_dips_opt[] = {
    {0x00, DIPS_ALWAYS, 0, 0, "ENGLISH"},
    {0x01, DIPS_ALWAYS, 0, 0, "GERMAN"},
    {0x02, DIPS_ALWAYS, 0, 0, "FRENCH"},
    {0x03, DIPS_ALWAYS, 0, 0, "SPANISH"},
    {0x00, DIPS_ALWAYS, 0, 0, "2-4"},
    {0x04, DIPS_ALWAYS, 0, 0, "3-5"},
    {0x08, DIPS_ALWAYS, 0, 0, "4-6"},
    {0x0c, DIPS_ALWAYS, 0, 0, "5-7"},
    {0x20, DIPS_ALWAYS, 0, 0, "HARD"},
    {0x00, DIPS_ALWAYS, 0, 0, "EASY"},
    {0x00, DIPS_ALWAYS, 0, 0, "10000"},
    {0x40, DIPS_ALWAYS, 0, 0, "12000"},
    {0x80, DIPS_ALWAYS, 0, 0, "15000"},
    {0xc0, DIPS_ALWAYS, 0, 0, "NONE"},
    {0x00, DIPS_ALWAYS, 0, 0, "2 COINS/1 CREDIT"},
    {0x01, DIPS_ALWAYS, 0, 0, "1 COIN/1 CREDIT"},
    {0x02, DIPS_ALWAYS, 0, 0, "1 COIN/2 CREDITS"},
    {0x03, DIPS_ALWAYS, 0, 0, "FREE PLAY"},
};

static const dips_game_t astdelux_dips = {
    "ASTEROIDS DELUXE", "astdelux", 2, 5, DIPS_LIVE,
    {0x00, 0xfd},
    {0xef, 0x03},
    astdelux_dips_sw, astdelux_dips_opt,
};
