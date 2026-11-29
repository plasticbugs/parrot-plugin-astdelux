// SPDX-License-Identifier: BSD-3-Clause
// Copyright (c) 2026 Parrot Cart
//
// adroms.h -- MAME 0.288's astdelux (rev 3) ROM set: each file's name, size
// and CRC-32 from asteroid.cpp's ROM_START, and where the board keeps it
// (lib/arcade's arc_rom_t). The plugin and its bench share it.
#pragma once
#include "adboard.h"
#include "arcade/arcroms.h"

#define AD_ROMS_INIT {                                          \
    {"036430-02.d1", 0x800, 0xa4d7a525, ad_rom6 + 0x0000},      \
    {"036431-02.ef1", 0x800, 0xd4004aae, ad_rom6 + 0x0800},     \
    {"036432-02.fh1", 0x800, 0x6d720c41, ad_rom6 + 0x1000},     \
    {"036433-03.j1", 0x800, 0x0dcc0be6, ad_rom6 + 0x1800},      \
    {"036800-02.r2", 0x800, 0xbb8cabe1, ad_vrom + 0x0000},      \
    {"036799-01.np2", 0x800, 0x7d511572, ad_vrom + 0x0800},     \
    {"034602-01.c8", 0x100, 0x97953db8, ad_prom},               \
}
#define AD_NROMS 7
