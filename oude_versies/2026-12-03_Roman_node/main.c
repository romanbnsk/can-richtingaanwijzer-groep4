/* *****************************************************************
 * CAN-node Richtingaanwijzer / Alarmlichten  -  groep 4
 * John Deere 7R tractornetwerk (CAN miniproject)
 *
 * Twee rollen, te kiezen met NODE_ONTVANGER in node_config.h:
 *
 * ZENDER (NODE_ONTVANGER 0) - de echte node 2:
 *   Leest de knoppen links / rechts / alarm en zendt de TOESTAND op
 *   CAN-ID 0x111 (groep 4 = CAN_GROEP 2), extended 29-bit:
 *     - direct bij elke wijziging (minimaal 20 ms ertussen)
 *     - en daarnaast elke 500 ms
 *   Byte 0 = bit0 links, bit1 rechts, bit2 alarm; byte 1 = alive counter.
 *
 * ONTVANGER (NODE_ONTVANGER 1) - test-achterlicht (gedrag node 3):
 *   Zendt zelf niets. Luistert naar 0x110 en 0x111 en laat de LEDs
 *   knipperen (1,5 Hz, alarm gaat voor). Komt er 1500 ms geen bericht,
 *   of staat de alive counter 3x stil, dan alarmlichten aan (veilig).
 * *****************************************************************/

#include <stdio.h>
#include "pico/stdlib.h"
#include "pico/cyw43_arch.h"
#include "mcp2515.h"
#include "mcp2515_regs.h"
#include "timer.h"
#include "richting.h"
#include "node_config.h"

#ifndef NODE_ONTVANGER
#define NODE_ONTVANGER 0
#endif

// Pinnen van de LEDs (gelijk aan richting.c), voor de ontvanger
#define LED_LINKS_PIN    14
#define LED_RECHTS_PIN   15
#define KNIPPER_HALF_MS  333     // 333 ms aan + 333 ms uit = 1,5 Hz

// ---------- Gedeelde variabelen (worden in de interrupt gevuld) ----------
volatile bool     rx_nieuw = false;
volatile uint32_t rx_id = 0;
volatile uint8_t  rx_len = 0;
volatile uint8_t  rx_data[8];
volatile uint32_t rx_aantal = 0;

volatile bool     err_nieuw = false;
volatile uint8_t  err_eflg = 0;
volatile uint8_t  err_tec = 0;

// Laatste bericht van node 2 (alleen gebruikt door de ontvanger)
volatile bool     richting_rx_nieuw = false;
volatile uint8_t  richting_rx_stand = 0;
volatile uint8_t  richting_rx_alive = 0;
volatile uint32_t richting_rx_tijd_ms = 0;

// ---------- CAN callbacks (kort houden: alleen opslaan!) ----------
void on_can_rx(CAN_DATA_FRAME_STRUCT *frame) {
    rx_id = frame->id;
    rx_len = frame->datalen;
    for (uint8_t i = 0; i < frame->datalen; i++) {
        rx_data[i] = frame->data[i];
    }
    rx_aantal++;
    rx_nieuw = true;

    // Bericht van node 2 (groep 1 of 2)? Dan bewaren voor de ontvanger
    if ((frame->id & CAN_MASK_BEIDE_GROEPEN) == CAN_ID_RICHTING_ALARM_BASIS &&
        frame->datalen == CAN_DLC_RICHTING_ALARM) {
        richting_rx_stand = frame->data[0];
        richting_rx_alive = frame->data[1];
        richting_rx_tijd_ms = get_time_ms();
        richting_rx_nieuw = true;
    }
}

void on_can_err(CAN_ERR_FRAME_STRUCT *err) {
    err_eflg = err->rEFLG;
    err_tec = err->rTEC;
    err_nieuw = true;
}

// ---------- Zenden (rol ZENDER) ----------
static uint8_t alive_counter = 0;

static void zend_richting(void) {
    CAN_DATA_FRAME_STRUCT frame;
    frame.id = CAN_ID_RICHTING_ALARM;
    frame.datalen = CAN_DLC_RICHTING_ALARM;
    frame.data[0] = richting_can_byte();
    frame.data[1] = alive_counter++;        // laatste byte = alive counter

    if (can_tx_extended_data_frame(&frame) != 0) {
        printf("Zenden mislukt: alle zendbuffers vol (geen ACK op de bus?)\n");
    }
}

// ---------- Ontvangen en knipperen (rol ONTVANGER) ----------
static uint8_t  ontv_stand = 0;            // laatst ontvangen byte 0
static uint8_t  ontv_vorige_alive = 0;
static uint8_t  ontv_alive_stil = 0;       // hoe vaak achter elkaar dezelfde alive
static bool     ontv_ooit_ontvangen = false;
static bool     ontv_veilig = true;        // true = alarmlichten (geen geldige zender)
static uint32_t ontv_fase_start_ms = 0;    // begin van het knipperen (aan-fase)

static const char *stand_tekst(uint8_t b) {
    if (b & RICHTING_BIT_ALARM)  return (b & RICHTING_BIT_LINKS) ? "ALARM+L" :
                                        (b & RICHTING_BIT_RECHTS) ? "ALARM+R" : "ALARM";
    if (b & RICHTING_BIT_LINKS)  return "LINKS";
    if (b & RICHTING_BIT_RECHTS) return "RECHTS";
    return "UIT";
}

static void ontvanger_taak(uint32_t nu) {
    // 1. Nieuw bericht van node 2 verwerken
    if (richting_rx_nieuw) {
        richting_rx_nieuw = false;
        uint8_t stand = richting_rx_stand;
        uint8_t alive = richting_rx_alive;

        if (ontv_ooit_ontvangen && can_alive_ok(alive, ontv_vorige_alive) == false) {
            ontv_alive_stil++;              // zelfde teller als vorige keer
        } else {
            ontv_alive_stil = 0;
        }
        ontv_vorige_alive = alive;
        ontv_ooit_ontvangen = true;

        if (stand != ontv_stand) {
            printf("Ontvangen: %-7s (byte0 0x%02X, alive %u)\n", stand_tekst(stand), stand, alive);
            ontv_stand = stand;
            ontv_fase_start_ms = nu;        // bij een wijziging direct met 'aan' beginnen
        }
    }

    // 2. Bewaking: timeout (3 x 500 ms) of bevroren alive counter
    bool veilig = !ontv_ooit_ontvangen
               || can_timeout(nu, richting_rx_tijd_ms, CAN_CYCLUS_RICHTING_ALARM_MS)
               || ontv_alive_stil >= 3;

    if (veilig != ontv_veilig) {
        ontv_veilig = veilig;
        ontv_fase_start_ms = nu;
        printf(veilig ? "!! Geen geldig bericht van node 2 -> VEILIGE TOESTAND (alarmlichten)\n"
                      : "Node 2 weer actief -> normale werking\n");
    }

    // 3. Lampen: alarm gaat voor richting, veilig = alarm
    uint8_t effectief = ontv_veilig ? RICHTING_BIT_ALARM : ontv_stand;
    bool fase = (((nu - ontv_fase_start_ms) / KNIPPER_HALF_MS) % 2) == 0;   // eerst aan

    bool links  = fase && (effectief & (RICHTING_BIT_ALARM | RICHTING_BIT_LINKS));
    bool rechts = fase && (effectief & (RICHTING_BIT_ALARM | RICHTING_BIT_RECHTS));
    if (effectief & RICHTING_BIT_ALARM) {
        links = rechts = fase;              // alarm: beide, ongeacht de richting
    }
    gpio_put(LED_LINKS_PIN, links);
    gpio_put(LED_RECHTS_PIN, rechts);
}

int main(void) {
    stdio_init_all();

    // Wacht max. 3 s tot de Serial Monitor verbonden is (zo mis je de eerste regels niet)
    for (int i = 0; i < 30 && !stdio_usb_connected(); i++) {
        sleep_ms(100);
    }

    printf("\n=== CAN-node Richtingaanwijzer / Alarm, CAN_GROEP %d, rol %s ===\n",
           CAN_GROEP, NODE_ONTVANGER ? "ONTVANGER (test-achterlicht)" : "ZENDER");
    printf("Zend-ID 0x%03X, can_matrix %s, kristal %d MHz, modus %s\n",
           CAN_ID_RICHTING_ALARM, CAN_MATRIX_VERSIE, MCP2515_KRISTAL_MHZ,
           CAN_TEST_LOOPBACK ? "LOOPBACK" : "NORMAAL");

    if (cyw43_arch_init() == 0) {
        cyw43_arch_gpio_put(CYW43_WL_GPIO_LED_PIN, 1);   // programma draait
    }

    richting_init();    // knoppen en LED-pinnen klaarzetten

    can_init(CAN_TEST_LOOPBACK ? REQOP_LOOPBACK : REQOP_NORMAL);
    can_set_rx_handler(&on_can_rx);
    can_set_err_handler(&on_can_err);

    // SPI-zelftest (testvolgorde stap a): lees CANSTAT terug
    uint8_t canstat = mcp2515_read_register(CANSTAT);
    printf("SPI-zelftest: CANSTAT = 0x%02X (verwacht 0x%02X) -> %s\n",
           canstat, CAN_TEST_LOOPBACK ? REQOP_LOOPBACK : REQOP_NORMAL,
           ((canstat & 0xE0) == (CAN_TEST_LOOPBACK ? REQOP_LOOPBACK : REQOP_NORMAL)) ? "OK" : "FOUT");

    uint32_t vorige_zend_ms = 0;
    uint32_t vorige_status_ms = 0;
    bool zend_wacht = false;          // wijziging die nog verstuurd moet worden

    while (true) {
        uint32_t nu = get_time_ms();

        if (NODE_ONTVANGER) {
            // ROL ONTVANGER: niets zenden, alleen reageren op node 2
            ontvanger_taak(nu);
        } else {
            // TAAK 1: knoppen uitlezen, bij een wijziging zo snel mogelijk zenden
            //         (maar minimaal 20 ms tussen twee berichten, can_matrix v1.0)
            if (richting_update(nu)) {
                printf("Knop: richting %s, alarm %s\n",
                       richting_naam(richting_huidig()), richting_alarm() ? "AAN" : "uit");
                zend_wacht = true;
            }
            if (zend_wacht && (nu - vorige_zend_ms) >= CAN_MIN_TUSSENTIJD_MS) {
                zend_wacht = false;
                zend_richting();
                vorige_zend_ms = nu;          // cyclus opnieuw laten beginnen
            }

            // TAAK 2: cyclisch zenden (elke 500 ms)
            if ((nu - vorige_zend_ms) >= CAN_CYCLUS_RICHTING_ALARM_MS) {
                vorige_zend_ms = nu;
                zend_richting();
            }

            // TAAK 3: controle-LEDs op de node
            richting_leds_update(nu);
        }

        // TAAK 4: ontvangen berichten en fouten tonen (printf nooit in de interrupt)
        can_service();
        if (rx_nieuw) {
            rx_nieuw = false;
            if (!NODE_ONTVANGER) {        // ontvanger print alleen wijzigingen
                printf("RX id 0x%03lX len %u:", (unsigned long)rx_id, rx_len);
                for (uint8_t i = 0; i < rx_len && i < 8; i++) {
                    printf(" %02X", rx_data[i]);
                }
                printf("\n");
            }
        }
        if (err_nieuw) {
            err_nieuw = false;
            printf("CAN-fout: EFLG 0x%02X, TEC %u\n", err_eflg, err_tec);
        }

        // TAAK 5: status elke seconde (met CANSTAT en TEC voor foutzoeken)
        if ((nu - vorige_status_ms) >= 1000) {
            vorige_status_ms = nu;
            if (NODE_ONTVANGER) {
                printf("Status ONTVANGER: stand %-7s | alive %3u | %s | ontvangen %lu | CANSTAT 0x%02X | TEC %u\n",
                       stand_tekst(ontv_stand), ontv_vorige_alive,
                       ontv_veilig ? "VEILIG (alarm)" : "ok",
                       (unsigned long)rx_aantal,
                       mcp2515_read_register(CANSTAT), mcp2515_read_register(TEC));
            } else {
                printf("Status: richting %-6s alarm %-3s | byte0 0x%02X | ontvangen %lu | CANSTAT 0x%02X | TEC %u\n",
                       richting_naam(richting_huidig()), richting_alarm() ? "AAN" : "uit",
                       richting_can_byte(), (unsigned long)rx_aantal,
                       mcp2515_read_register(CANSTAT), mcp2515_read_register(TEC));
            }
        }
    }
}