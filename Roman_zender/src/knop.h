/*
 * Project  : CAN-bus richtingaanwijzer en alarmlichten
 * Groep    : 4
 * Auteur   : Roman Boulba
 * Versie   : 5.6
 * Bestand  : knop.h
 * Functie  : Knoppen uitlezen zonder contactdender.
 */
#ifndef KNOP_H
#define KNOP_H

#include <stdint.h>
#include <stdbool.h>

// Drukknop tussen GPIO en GND, met interne pull-up en non-blocking debouncing
typedef struct {
    unsigned int pin;
    bool stabiel;       // laatst geaccepteerde stand (true = ingedrukt)
    bool vorige_ruw;    // laatst gelezen ruwe stand
    uint32_t sinds;     // tijdstip (ms) van de laatste ruwe verandering
} knop_t;

void knop_init(knop_t *k, unsigned int pin);

// Geeft precies één keer 'true' op het moment dat de knop wordt ingedrukt
bool knop_ingedrukt(knop_t *k, uint32_t nu_ms);

#endif
