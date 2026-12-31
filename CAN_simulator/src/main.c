/*
 * Project  : CAN-bus richtingaanwijzer en alarmlichten
 * Groep    : 4
 * Auteurs  : Roman Boulba en Ian den Biggelaar
 * Versie   : 5.6
 * Bestand  : main.c
 * Functie  : Simulator van de berichten van de andere groepen.
 */
// Gebruik de simulator alleen op de eigen testbus.
// De andere groepen worden nagebootst met voorbeelddata.
#include <stdio.h>
#include "pico/stdlib.h"
#include "hardware/gpio.h"
#include "hardware/sync.h"
#include "mcp2515_regs.h"
#include "protocol.h"
#include "can_start.h"

// ---------------- Instellingen ----------------

// 0 = realistisch: elk bericht op zijn eigen cyclustijd (zoals de echte klas)
// 1 = stress: alles zo snel als het kan, om de bus vol te zetten
#define MODUS_STRESS            0

// Ook de (optionele) terugmeldingen van alle groepen zenden (0x2..)
#define MET_TERUGMELDINGEN      1
#define TERUG_DLC               2       // lengte kiest elke groep zelf, wij nemen 2
#define TERUG_CYCLUS_MS         1000

// Onze eigen ID's NIET zenden, die komen van onze echte zender en ontvanger
#define ONZE_ZEND_ID            CAN_ID_RICHTING_ALARM
#define ONZE_TERUG_ID           CAN_ID_RICHTING_ALARM_TERUG

#define PIN_LED_LINKS           LED_LINKS_PIN   // wisselt elke seconde van stand
#define PIN_LED_RECHTS          LED_RECHTS_PIN  // aan bij zendfouten of een seconde zonder nieuwe frames


// ---------------- De berichten ----------------

typedef struct {
    uint32_t    id;
    uint8_t     dlc;
    uint16_t    cyclus_ms;
    const char *naam;
    uint32_t    volgende_ms;
    uint8_t     alive;
    uint32_t    verzonden;
} BERICHT;

typedef struct {
    uint32_t    basis;
    uint8_t     dlc;
    uint16_t    cyclus_ms;
    const char *naam;
    bool        heeft_terug;
} NODE;

// Alle nodes uit can_matrix.h 2.0
static const NODE nodes[] = {
    { CAN_ID_CLAXON_KNOP_BASIS,     CAN_DLC_CLAXON_KNOP,     CAN_CYCLUS_CLAXON_KNOP_MS,     "Claxon knop",    true  },
    { CAN_ID_RICHTING_ALARM_BASIS,  CAN_DLC_RICHTING_ALARM,  CAN_CYCLUS_RICHTING_ALARM_MS,  "Richting/alarm", true  },
    { CAN_ID_ACHTERLICHT_BASIS,     CAN_DLC_ACHTERLICHT,     CAN_CYCLUS_ACHTERLICHT_MS,     "Achterlicht",    true  },
    { CAN_ID_AUTOPILOT_BASIS,       CAN_DLC_AUTOPILOT,       CAN_CYCLUS_AUTOPILOT_MS,       "Autopilot",      true  },
    { CAN_ID_VERSNELLINGSBAK_BASIS, CAN_DLC_VERSNELLINGSBAK, CAN_CYCLUS_VERSNELLINGSBAK_MS, "Versnelling",    true  },
    { CAN_ID_ENGINE_POWER_BASIS,    CAN_DLC_ENGINE_POWER,    CAN_CYCLUS_ENGINE_POWER_MS,    "Engine power",   true  },
    { CAN_ID_ENGINE_STATUS_BASIS,   CAN_DLC_ENGINE_STATUS,   CAN_CYCLUS_ENGINE_STATUS_MS,   "Engine status",  true  },
    { CAN_ID_GPS_POSITIE_BASIS,     CAN_DLC_GPS_POSITIE,     CAN_CYCLUS_GPS_MS,             "GPS positie",    true  },
    { CAN_ID_GPS_STATUS_BASIS,      CAN_DLC_GPS_STATUS,      CAN_CYCLUS_GPS_MS,             "GPS status",     false },
    { CAN_ID_DASHBOARD_BASIS,       CAN_DLC_DASHBOARD,       CAN_CYCLUS_DASHBOARD_MS,       "Dashboard",      true  },
    { CAN_ID_CLAXON_BASIS,          CAN_DLC_CLAXON,          CAN_CYCLUS_CLAXON_MS,          "Claxon",         true  },
};
#define AANTAL_NODES    (sizeof(nodes) / sizeof(nodes[0]))

static BERICHT berichten[4 * AANTAL_NODES];
static int aantal_berichten = 0;

// Schatting van de eigen busbelasting. Het aantal extra bits hangt af van de data.
static uint32_t bits_van(uint8_t dlc) { return 80 + 10 * dlc; }

static void voeg_toe(uint32_t id, uint8_t dlc, uint16_t cyclus, const char *naam)
{
    if( id == ONZE_ZEND_ID || id == ONZE_TERUG_ID ) return;
    BERICHT *b = &berichten[aantal_berichten++];
    b->id = id;
    b->dlc = dlc;
    b->cyclus_ms = cyclus;
    b->naam = naam;
    b->alive = 0;
    b->verzonden = 0;
}

static void maak_lijst(void)
{
    for( unsigned n = 0; n < AANTAL_NODES; n++ ) {
        for( int groep = 0; groep < 2; groep++ ) {
            voeg_toe(nodes[n].basis + groep, nodes[n].dlc, nodes[n].cyclus_ms, nodes[n].naam);
        }
    }
    if( MET_TERUGMELDINGEN ) {
        for( unsigned n = 0; n < AANTAL_NODES; n++ ) {
            if( !nodes[n].heeft_terug ) continue;
            for( int groep = 0; groep < 2; groep++ ) {
                voeg_toe(nodes[n].basis + CAN_OFFSET_TERUG + groep, TERUG_DLC, TERUG_CYCLUS_MS, "terugmelding");
            }
        }
    }
}


// ---------------- Zenden ----------------

static uint32_t frames_deze_sec = 0;
static uint32_t bits_deze_sec = 0;
static uint32_t mislukt_deze_sec = 0;

// Probeert bericht b te zenden. Geeft false als alle 3 de zendbuffers vol zitten.
static bool zend(BERICHT *b, uint32_t nu)
{
    CAN_DATA_FRAME_STRUCT f;
    uint8_t laatste = (b->dlc >= 1 && b->dlc <= 8) ? b->dlc - 1 : 0;
    f.id = b->id;
    f.datalen = laatste + 1;
    for( int i = 0; i < laatste; i++ ) {
        f.data[i] = (uint8_t)(b->alive + 17 * i);   // iets dat verandert
    }
    // De lampen van groep 4 mogen niet reageren op deze opdrachten op 0x110.
    if (b->id == CAN_ID_RICHTING_ALARM_BASIS) {
        const uint8_t standen[] = {0, RICHTING_BIT_LINKS, RICHTING_BIT_RECHTS, RICHTING_BIT_ALARM};
        f.data[0] = standen[b->alive % 4];
    }
    f.data[laatste] = b->alive;                      // laatste byte = alive-teller

    if( can_tx_extended_data_frame(&f) ) {
        mislukt_deze_sec++;
        return false;
    }
    b->alive++;
    b->verzonden++;
    b->volgende_ms = nu + b->cyclus_ms;
    frames_deze_sec++;
    bits_deze_sec += bits_van(b->dlc);
    return true;
}

static void zend_alles_wat_aan_de_beurt_is(uint32_t nu)
{
    static int start = 0;   // eerlijk rondgaan bij volle buffers

    for( int k = 0; k < aantal_berichten; k++ ) {
        BERICHT *b = &berichten[(start + k) % aantal_berichten];
        if( MODUS_STRESS || (int32_t)(nu - b->volgende_ms) >= 0 ) {
            if( !zend(b, nu) ) {
                start = (start + k) % aantal_berichten;   // volgende keer hier verder
                return;
            }
        }
    }
}


// ---------------- Opstarten ----------------

static void print_lijst(void)
{
    uint32_t bits_per_sec = 0;
    printf("  ID      lengte  cyclus  node\n");
    for( int i = 0; i < aantal_berichten; i++ ) {
        BERICHT *b = &berichten[i];
        printf("  0x%.3lX   %u       %4u ms  %s\n",
               (unsigned long)b->id, b->dlc, b->cyclus_ms, b->naam);
        bits_per_sec += bits_van(b->dlc) * (1000 / b->cyclus_ms);
    }
    printf("%d berichten. Verwachte busbelasting (realistisch): %.1f %%\n\n",
           aantal_berichten, 100.0f * bits_per_sec / CAN_BITRATE);
}

// We lezen 0x111 mee om de melding voor het dashboard te controleren.
static volatile Bewaking binnen;

static void lees_licht(CAN_DATA_FRAME_STRUCT *f)
{
    Bewaking b = binnen;
    if (verwerk(&b, f, to_ms_since_boot(get_absolute_time()), false)) binnen = b;
}

static const char *dashboard(void)
{
    uint32_t irq = save_and_disable_interrupts();
    if (mcp2515_read_register(CANINTF) & (RX0IF | RX1IF | ERRIF | MERRF))
        mcp2515_callback(MCP_INT_PIN, GPIO_IRQ_EDGE_FALL);
    Bewaking b = binnen;
    restore_interrupts(irq);
    uint32_t tijd = to_ms_since_boot(get_absolute_time());
    // Een ontbrekend bericht is iets anders dan een zender die uitval van Ian meldt.
    if (storing(b, tijd, false)) return "0x111 ontbreekt of teller staat stil";
    if (!b.gezien) return "wachten op 0x111";
    return (b.status & COMM_STORING) ? "STORING verbinding Ian" : "OK";
}

int main(void)
{
    stdio_init_all();

    gpio_init(PIN_LED_LINKS);  gpio_set_dir(PIN_LED_LINKS,  GPIO_OUT);
    gpio_init(PIN_LED_RECHTS); gpio_set_dir(PIN_LED_RECHTS, GPIO_OUT);
    gpio_put(PIN_LED_LINKS, 1); gpio_put(PIN_LED_RECHTS, 1);
    sleep_ms(1000);
    gpio_put(PIN_LED_LINKS, 0); gpio_put(PIN_LED_RECHTS, 0);

    for( int i = 0; i < 20 && !stdio_usb_connected(); i++ ) sleep_ms(100);

    // Pico 2: INT-pin eerst als ingang instellen
    gpio_init(MCP_INT_PIN);
    gpio_set_dir(MCP_INT_PIN, GPIO_IN);

    binnen.tijd = to_ms_since_boot(get_absolute_time());
    can_set_rx_handler(lees_licht);
    can_set_filter(ONZE_ZEND_ID, CAN_MASK_EXACT);
    bool spi_ok = can_start();

    maak_lijst();

    printf("\n=== CAN SIMULATOR v" VERSIE ", matrix %s, modus %s ===\n",
           CAN_MATRIX_VERSIE, MODUS_STRESS ? "STRESS (zo snel mogelijk)" : "REALISTISCH");
    printf("Zendt alle groepen behalve 0x%.3X en 0x%.3X (die van ons)\n",
           ONZE_ZEND_ID, ONZE_TERUG_ID);
    printf("ALLEEN OP JE EIGEN TESTBUS GEBRUIKEN\n\n");
    print_lijst();

    // Laat de berichten 7 ms na elkaar starten om de zendbuffers te ontzien.
    uint32_t nu = to_ms_since_boot(get_absolute_time());
    for( int i = 0; i < aantal_berichten; i++ ) {
        berichten[i].volgende_ms = nu + 7u * i;
    }

    uint32_t t_status = nu;
    bool led = false;

    while( true ) {
        nu = to_ms_since_boot(get_absolute_time());

        if( spi_ok ) zend_alles_wat_aan_de_beurt_is(nu);

        // Elke seconde een statusregel
        if( nu - t_status >= 1000 ) {
            // Reageert de module niet of is hij herstart, dan stellen we hem opnieuw in.
            if( !spi_ok || !mcp2515_in_orde() ) {
                spi_ok = can_herstel();
                printf("FOUT SPI: MCP2515 %s\n", spi_ok ? "opnieuw ingesteld, we gaan verder"
                                                        : "reageert niet, volgende poging over 1 s");
            }
            uint8_t tec = mcp2515_read_register(TEC);
            uint8_t rec = mcp2515_read_register(REC);

            printf("Dashboardcontrole: %s\n", dashboard());
            printf("[%7lu ms] in buffer: %3lu/s | eigen geschatte belasting ~%4.1f %% | buffers vol: %lu | TEC=%u REC=%u\n",
                   (unsigned long)nu, (unsigned long)(1000ull * frames_deze_sec / (nu - t_status)),
                   100000.0f * bits_deze_sec / ((float)CAN_BITRATE * (nu - t_status)),
                   (unsigned long)mislukt_deze_sec, tec, rec);

            if( frames_deze_sec == 0 ) {
                printf("  Geen nieuwe frames in de buffer. Hangt er een andere node aan die ACK geeft?\n");
            }

            led = !led;
            gpio_put(PIN_LED_LINKS, led);
            gpio_put(PIN_LED_RECHTS, tec > 0 || (frames_deze_sec == 0));

            frames_deze_sec = 0;
            bits_deze_sec = 0;
            mislukt_deze_sec = 0;
            t_status = nu;
        }
    }
}
