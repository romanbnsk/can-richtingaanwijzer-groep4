/* *************************************************

main.h - node Richtingaanwijzer / Alarmlichten (groep 4)

v2.0    2026-11-19: Initial version
v3.0    2026-11-26: Klasafspraken
v3.1    2026-11-26: Functies per stap
v5.0    2026-12-10: Basis 2.0: ontvanger met hardwarefilter, knoppen uit te zetten
v5.2    2026-12-10: Vangnet: berichten ook ophalen zonder interrupt

***************************************************/

#ifndef MAIN_INC
#define MAIN_INC

#include "stdio.h"
#include "pico/stdlib.h"
#include "hardware/gpio.h"
#include "hardware/sync.h"
#include "mcp2515.h"
#include "mcp2515_regs.h"

// Thuis testen zonder bus: 1. Op de echte bus: 0.
#ifndef TEST_LOOPBACK
#define TEST_LOOPBACK   0
#endif

// Wat doet deze node?
//   0 = ontvanger: stand van onze zender (0x111) ontvangen en de lampjes laten knipperen
//   1 = zender:    knoppen lezen en de stand zelf op 0x111 zetten
#define KNOPPEN_AAN     0

// Ontvanger: stuurt de stand van de lampjes terug naar de zender op 0x211.
// Optioneel. Alleen aanzetten als onze zender daar ook naar luistert.
#define TERUGMELDING_AAN    0

// Knoppen (naar GND) en lampjes
#define PIN_BTN_LINKS   10
#define PIN_BTN_RECHTS  11
#define PIN_BTN_ALARM   12
#define PIN_LED_LINKS   14
#define PIN_LED_RECHTS  15

// Wij zijn groep 4 = tweede groep van de richtingaanwijzer, dus CAN_GROEP 2.
// Alle ID's, lengtes en tijden komen uit de klasafspraak can_matrix.h
#define CAN_GROEP       2
#include "can_matrix.h"

// 1 = filter uit: alles van de bus komt binnen en de monitor laat zien welke
// ID's er langskomen. Handig om te testen. Op de klassenbus weer op 0 zetten.
#define BUS_MONITOR     1

// Het hardwarefilter laat alleen dit ID binnen
#if KNOPPEN_AAN
#define ONTVANG_ID      CAN_ID_RICHTING_ALARM_TERUG     // 0x211, terugmelding
#else
#define ONTVANG_ID      CAN_ID_RICHTING_ALARM           // 0x111, onze zender
#endif

// Betekenis van de bits in het bericht van de zender (0x111, byte 0)
#define BIT_LINKS       0x01
#define BIT_RECHTS      0x02
#define BIT_ALARM       0x04

// Terugmelding (0x211, byte 0 = lampjes aan, byte 1 = lampjes kapot)
#define LAMP_LINKS          0x04
#define LAMP_RECHTS         0x08
#define LAMP_ALARM          0x10
#define LAMP_VEILIGE_STAND  0x20
#define TERUG_DLC           3
#define TERUG_CYCLUS_MS     1000

// Foutvlaggen in EFLG
#define EFLG_TXEP       0x10    // error passive
#define EFLG_TXBO       0x20    // bus-off

// Tijden in ms
#define KNIPPER_HALF_MS     333     // 333 aan + 333 uit = 1,5 Hz
#define DENDER_MS           20
#define FOUT_CHECK_MS       1000

#define MCP_INT_PIN     21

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

uint8_t lampen_stand(uint32_t nu);
void stuur_lampjes(uint32_t nu);
void zend_terugmelding(uint32_t nu);
void leds(bool l, bool r);

void haal_berichten_op(uint32_t nu);
void bewaak_bus(uint32_t nu);

const char *status_tekst(uint8_t b);
void debug_dataframe(CAN_DATA_FRAME_STRUCT *frame);
void debug_errframe(CAN_ERR_FRAME_STRUCT *err);

#endif
