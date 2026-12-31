/*
 * Project  : CAN-bus richtingaanwijzer en alarmlichten
 * Groep    : 4
 * Auteur   : Roman Boulba
 * Versie   : 5.6
 * Bestand  : knop.c
 * Functie  : Knoppen uitlezen zonder contactdender.
 */
#include "knop.h"
#include "pico/stdlib.h"

#define DEBOUNCE_MS 30   // knop moet 30 ms stabiel zijn

void knop_init(knop_t *k, unsigned int pin) {
    k->pin = pin;
    k->stabiel = false;
    k->vorige_ruw = false;
    k->sinds = 0;

    gpio_init(pin);
    gpio_set_dir(pin, GPIO_IN);
    gpio_pull_up(pin);           // los = 1, ingedrukt = 0 (knop naar GND)
}

bool knop_ingedrukt(knop_t *k, uint32_t nu_ms) {
    bool ruw = !gpio_get(k->pin);    // De knop trekt de ingang naar massa.

    if (ruw != k->vorige_ruw) {      // Na elke verandering begint de wachttijd opnieuw.
        k->vorige_ruw = ruw;
        k->sinds = nu_ms;
    } else if ((nu_ms - k->sinds) >= DEBOUNCE_MS && ruw != k->stabiel) {
        k->stabiel = ruw;            // lang genoeg stabiel: accepteren
        if (ruw) {
            return true;             // Vasthouden telt als één druk.
        }
    }
    return false;
}
