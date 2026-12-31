/*
 * Project  : CAN-bus richtingaanwijzer en alarmlichten
 * Groep    : 4
 * Auteurs  : Roman Boulba en Ian den Biggelaar
 * Versie   : 5.6
 * Bestand  : can_start.h
 * Functie  : MCP2515 starten, controleren en herstellen na een SPI-storing.
 */
#pragma once
#include <stdio.h>
#include "pico/stdlib.h"
#include "mcp2515_regs.h"
#include "protocol.h"

#define START_POGINGEN      3
#define START_PAUZE_MS      100u
#define MODUS_MASKER        0xE0u   // bovenste drie bits van CANSTAT

// Een losse SO-draad kan ook 0 opleveren, en 0 is toevallig de normale modus.
// Daarom lezen we ook de timingregisters terug. Na een spanningsdip staan die
// weer op 0, dus ook een herstarte module valt hier op.
static inline bool mcp2515_in_orde(void) {
    return (mcp2515_read_register(CANSTAT) & MODUS_MASKER) == REQOP_NORMAL
        && mcp2515_read_register(CNF1) == CAN_CNF1_8MHZ
        && mcp2515_read_register(CNF2) == CAN_CNF2_8MHZ
        && mcp2515_read_register(CNF3) == CAN_CNF3_8MHZ;
}

// Een enkele poging. De hoofdlus gebruikt deze elke seconde bij een storing.
static inline bool can_herstel(void) {
    can_init(REQOP_NORMAL);
    return mcp2515_in_orde();
}

// Opstarten met maximaal drie pogingen.
static inline bool can_start(void) {
    for (int poging = 1; poging <= START_POGINGEN; poging++) {
        if (can_herstel()) return true;
        printf("FOUT SPI: MCP2515 reageert niet, poging %d van %d\n", poging, START_POGINGEN);
        if (poging < START_POGINGEN) sleep_ms(START_PAUZE_MS);
    }
    return false;
}
