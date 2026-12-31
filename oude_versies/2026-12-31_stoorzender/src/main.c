/* *************************************************

CAN stoorzender - de rest van de klas nabootsen

Dit bordje zendt de berichten van ALLE andere groepen uit de
klasafspraak (can_matrix.h 2.0), met de juiste ID's, lengtes en
cyclustijden. Zo test je op je eigen stukje bus of jullie zender en
ontvanger (groep 4, 0x111) blijven werken als de hele klas meedoet:

  - laat het hardwarefilter van de ontvanger echt alleen 0x111 door?
  - knipperen de lampjes nog netjes met zoveel verkeer op de bus?
  - blijven TEC en REC bij iedereen op 0?

LET OP: alleen gebruiken op je EIGEN testbus. Op de klassenbus zend
je dan op de ID's van andere groepen, en dat botst met hun nodes.

Aansluiting: precies hetzelfde als de gewone node (MCP2515 op SPI0,
INT op GP21, LED's op GP14 en GP15).

Hoe je dit bestand leest: eerst maken we bovenin een lijstje van alle
berichten die de klas zou sturen. In main() zetten we de bus klaar en
daarna draait er een lus die telkens kijkt welk bericht aan de beurt is
en dat verstuurt. Elke seconde komt er een regel in de monitor met hoe
vol de bus zit.

***************************************************/

#include <stdio.h>
#include "pico/stdlib.h"
#include "hardware/gpio.h"
#include "mcp2515.h"
#include "mcp2515_regs.h"

// can_matrix.h wil een groep weten. Voor de stoorzender maakt het niet
// uit, we gebruiken alleen de _BASIS-ID's en rekenen zelf groep 1 en 2 uit.
#define CAN_GROEP       2
#include "can_matrix.h"

// ---------------- Instellingen ----------------

// 0 = realistisch: elk bericht op zijn eigen cyclustijd (zoals de echte klas)
// 1 = stress: alles zo snel als het kan, om de bus vol te zetten
#define MODUS_STRESS            0

// Ook de (optionele) terugmeldingen van alle groepen zenden (0x2..)
#define MET_TERUGMELDINGEN      1
#define TERUG_DLC               2       // lengte kiest elke groep zelf, wij nemen 2
#define TERUG_CYCLUS_MS         1000

// Onze eigen ID's NIET zenden, die komen van onze echte zender en ontvanger
#define ONZE_ZEND_ID            0x111
#define ONZE_TERUG_ID           0x211

#define PIN_LED_LINKS           14      // knippert 1x per seconde: ik leef
#define PIN_LED_RECHTS          15      // aan: zenden lukt niet of busfouten
#define MCP_INT_PIN             21


// ---------------- De berichten ----------------

typedef struct {
    uint32_t    id;
    uint8_t     dlc;
    uint16_t    cyclus_ms;
    const char *naam;
    uint32_t    t_laatst;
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

static BERICHT berichten[64];
static int aantal_berichten = 0;

// Een extended frame met s databytes is in het slechtste geval 80 + 10*s bits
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
    f.data[laatste] = b->alive;                      // laatste byte = alive-teller

    if( can_tx_extended_data_frame(&f) ) {
        mislukt_deze_sec++;
        return false;
    }
    b->alive++;
    b->verzonden++;
    b->t_laatst = nu;
    frames_deze_sec++;
    bits_deze_sec += bits_van(b->dlc);
    return true;
}

static void zend_alles_wat_aan_de_beurt_is(uint32_t nu)
{
    static int start = 0;   // eerlijk rondgaan bij volle buffers

    for( int k = 0; k < aantal_berichten; k++ ) {
        BERICHT *b = &berichten[(start + k) % aantal_berichten];
        if( MODUS_STRESS || nu - b->t_laatst >= b->cyclus_ms ) {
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

    // We willen zelf niets ontvangen: filter op een test-ID dat niemand gebruikt
    can_set_filter(0x7FF, CAN_MASK_EXACT);
    can_init(REQOP_NORMAL);

    maak_lijst();

    printf("\n=== CAN STOORZENDER, matrix %s, modus %s ===\n",
           CAN_MATRIX_VERSIE, MODUS_STRESS ? "STRESS (zo snel mogelijk)" : "REALISTISCH");
    printf("Zendt alle groepen behalve 0x%.3X en 0x%.3X (die van ons)\n",
           ONZE_ZEND_ID, ONZE_TERUG_ID);
    printf("ALLEEN OP JE EIGEN TESTBUS GEBRUIKEN\n\n");
    print_lijst();

    // Startmomenten uit elkaar trekken, anders gaat alles tegelijk
    uint32_t nu = to_ms_since_boot(get_absolute_time());
    for( int i = 0; i < aantal_berichten; i++ ) {
        berichten[i].t_laatst = nu - berichten[i].cyclus_ms + 7 * i;
    }

    uint32_t t_status = nu;
    bool led = false;

    while( true ) {
        nu = to_ms_since_boot(get_absolute_time());

        zend_alles_wat_aan_de_beurt_is(nu);

        // Elke seconde een statusregel
        if( nu - t_status >= 1000 ) {
            uint8_t tec = mcp2515_read_register(TEC);
            uint8_t rec = mcp2515_read_register(REC);

            printf("[%7lu ms] verzonden: %3lu/s | busbelasting ~%4.1f %% | buffers vol: %lu | TEC=%u REC=%u\n",
                   (unsigned long)nu, (unsigned long)frames_deze_sec,
                   100.0f * bits_deze_sec / CAN_BITRATE,
                   (unsigned long)mislukt_deze_sec, tec, rec);

            if( frames_deze_sec == 0 ) {
                printf("  Er gaat niets de bus op. Hangt er een andere node aan die ACK geeft?\n");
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
