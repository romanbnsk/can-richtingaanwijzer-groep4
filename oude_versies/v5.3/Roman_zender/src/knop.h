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