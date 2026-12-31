/* *************************************************

main.h - node Richtingaanwijzer / Alarmlichten

v2.0    2026-11-19: Initial version
v3.0    2026-11-26: Klasafspraken
v3.1    2026-11-26: Opgesplitst in functies

***************************************************/

#ifndef MAIN_INC
#define MAIN_INC

#include "stdio.h"
#include "pico/stdlib.h"
#include "hardware/gpio.h"
#include "mcp2515.h"
#include "mcp2515_regs.h"

// Thuis testen zonder bus: 1. Op de echte bus: 0.
#ifndef TEST_LOOPBACK
#define TEST_LOOPBACK   0
#endif

// Knoppen (naar GND) en verklikker-LED's
#define PIN_BTN_LINKS   10
#define PIN_BTN_RECHTS  11
#define PIN_BTN_ALARM   12
#define PIN_LED_LINKS   14
#define PIN_LED_RECHTS  15

// Wij zijn groep 1 of 2, dat bepaalt ons ID (0x110 of 0x111).
// Alle ID's, lengtes en tijden komen uit de klasafspraak can_matrix.h
#define CAN_GROEP       2
#include "can_matrix.h"

// Betekenis van de bits in ons bericht
#define BIT_LINKS       0x01
#define BIT_RECHTS      0x02
#define BIT_ALARM       0x04

// Tijden in ms
#define KNIPPER_HALF_MS     333     // 333 aan + 333 uit = 1,5 Hz
#define DENDER_MS           20
#define FOUT_CHECK_MS       1000

typedef struct {
    uint     pin;
    bool     stabiel;
    bool     ruw;
    uint32_t sinds_ms;
} KNOP_STRUCT;

typedef enum { RICHTING_UIT, RICHTING_LINKS, RICHTING_RECHTS } RICHTING_ENUM;

void init_hardware(void);
void init_can(void);
void fout_stop(int code, const char *melding);

void lees_knoppen(uint32_t nu);
bool knop_gedrukt(KNOP_STRUCT *k, uint32_t nu);
void verwerk_knoppen(bool links, bool rechts, bool alarm_knop);

void zend_status(uint32_t nu);
uint8_t status_byte(void);

void on_can_rx(CAN_DATA_FRAME_STRUCT *frame);
void on_can_err(CAN_ERR_FRAME_STRUCT *err);

void stuur_verklikkers(uint32_t nu);
void leds(bool l, bool r);

void bewaak_bus(uint32_t nu);

const char *status_tekst(uint8_t b);
void debug_dataframe(CAN_DATA_FRAME_STRUCT *frame);
void debug_errframe(CAN_ERR_FRAME_STRUCT *err);

#endif
