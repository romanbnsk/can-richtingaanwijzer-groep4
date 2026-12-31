#ifndef RICHTING_H
#define RICHTING_H

#include <stdint.h>
#include <stdbool.h>

// Toestandsmachine richtingaanwijzer / alarmlichten (applicatielaag)
typedef enum {
    RICHTING_UIT = 0,
    RICHTING_LINKS,
    RICHTING_RECHTS
} richting_t;

// Pinnen van knoppen en controle-LEDs instellen
void richting_init(void);

// Knoppen uitlezen; geeft true als de toestand is gewijzigd
bool richting_update(uint32_t nu_ms);

// Controle-LEDs op de node laten knipperen volgens de toestand (1,5 Hz)
void richting_leds_update(uint32_t nu_ms);

// Toestand als CAN-byte 0 (RICHTING_BIT_LINKS / _RECHTS / _ALARM)
uint8_t richting_can_byte(void);

// Leesbare toestand voor de terminal
richting_t richting_huidig(void);
bool richting_alarm(void);
const char *richting_naam(richting_t r);

#endif