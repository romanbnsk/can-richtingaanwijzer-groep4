/* *************************************************

CAN node Richtingaanwijzer / Alarmlichten

Met drie knoppen zet je links, rechts of alarm aan. De stand gaat
elke 500 ms (en direct bij een druk op een knop) de CAN-bus op.
Het achterlicht laat de echte lampen knipperen. Wij laten alleen
onze eigen verklikker-LED's meeknipperen.

v1.0    2026-11-12: Eerste versie
v2.0    2026-11-19: Callbacks, opzet volgens lesvoorbeeld
v3.0    2026-11-26: Klasafspraken (11-bit id 0x110/0x111, 500 ms)
v3.1    2026-11-26: Hoofdlus opgesplitst in functies
v4.0    2026-12-03: can_matrix.h 1.0 van de klas (29-bit, achterlicht 0x120/0x121)

***************************************************/

#include "main.h"

static KNOP_STRUCT k_links  = { .pin = PIN_BTN_LINKS  };
static KNOP_STRUCT k_rechts = { .pin = PIN_BTN_RECHTS };
static KNOP_STRUCT k_alarm  = { .pin = PIN_BTN_ALARM  };

// De stand van de schakelaar
static RICHTING_ENUM richting = RICHTING_UIT;
static bool alarm = false;

static uint8_t  can_mode;
static uint8_t  alive = 0;
static uint8_t  vorige_status = 0xFF;   // zodat het eerste bericht altijd gaat
static uint32_t t_zend = 0;
static uint32_t aantal_verzonden = 0;
static uint32_t zend_mislukt = 0;

// Deze worden in de interrupt aangepast, daarom volatile
static volatile bool     achterlicht_gezien = false;
static volatile uint8_t  achterlicht_defect = 0;
static volatile uint32_t t_achterlicht = 0;
static volatile uint32_t eigen_terug = 0;
static volatile bool     err_nieuw = false;
static CAN_ERR_FRAME_STRUCT laatste_err;

static uint32_t t_fout = 0;


int main() {

    init_hardware();
    init_can();

    while (true) {
        uint32_t nu = to_ms_since_boot(get_absolute_time());

        lees_knoppen(nu);           // welke knop is ingedrukt?
        zend_status(nu);            // stand op de bus zetten
        can_service();              // berichten van het achterlicht binnenhalen
        stuur_verklikkers(nu);      // LED's laten knipperen
        bewaak_bus(nu);             // gaat er iets mis op de bus?
    }
}


/* ---------------- Opstarten ---------------- */

void init_hardware(void)
{
    stdio_init_all();

    KNOP_STRUCT *knoppen[] = { &k_links, &k_rechts, &k_alarm };
    for(int i = 0; i < 3; i++) {
        gpio_init(knoppen[i]->pin);
        gpio_set_dir(knoppen[i]->pin, GPIO_IN);
        gpio_pull_up(knoppen[i]->pin);
    }
    gpio_init(PIN_LED_LINKS);  gpio_set_dir(PIN_LED_LINKS,  GPIO_OUT);
    gpio_init(PIN_LED_RECHTS); gpio_set_dir(PIN_LED_RECHTS, GPIO_OUT);

    // Even beide LED's aan, dan zie je dat de Pico draait
    leds(1, 1); sleep_ms(1000); leds(0, 0);

    // Wacht max. 2 s op de seriele monitor, anders missen we de eerste regels
    for(int i = 0; i < 20 && !stdio_usb_connected(); i++) sleep_ms(100);

    printf("\n=== Richtingaanwijzer/Alarmlichten v4.0 (groep %d) ===\n", CAN_GROEP);
    printf("can_matrix %s, 29-bit id 0x%.3X elke %d ms, luistert naar 0x%.3X en 0x%.3X\n",
           CAN_MATRIX_VERSIE, CAN_ID_RICHTING_ALARM, CAN_CYCLUS_RICHTING_ALARM_MS,
           CAN_ID_ACHTERLICHT_BASIS, CAN_ID_ACHTERLICHT_BASIS + 1);
}

void init_can(void)
{
    can_mode = TEST_LOOPBACK ? REQOP_LOOPBACK : REQOP_NORMAL;
    if( can_init(can_mode) ) {
        fout_stop(1, "MCP2515 reageert niet via SPI");
    }
    can_set_rx_handler(&on_can_rx);
    can_set_err_handler(&on_can_err);
    printf("Mode: %s\n\n", TEST_LOOPBACK ? "LOOPBACK" : "NORMAL");

    // 2x kort knipperen: CAN is klaar
    leds(1, 1); sleep_ms(100); leds(0, 0); sleep_ms(100);
    leds(1, 1); sleep_ms(100); leds(0, 0);
}

// Hier kom je niet meer uit. De LED's knipperen het foutnummer.
void fout_stop(int code, const char *melding)
{
    while (true) {
        printf("*** FOUT %d: %s (CANSTAT=0x%.2X)\n", code, melding, mcp2515_read_register(CANSTAT));
        for(int i = 0; i < code; i++) {
            leds(1, 1); sleep_ms(300);
            leds(0, 0); sleep_ms(300);
        }
        sleep_ms(1500);
    }
}


/* ---------------- Knoppen ---------------- */

void lees_knoppen(uint32_t nu)
{
    verwerk_knoppen(knop_gedrukt(&k_links,  nu),
                    knop_gedrukt(&k_rechts, nu),
                    knop_gedrukt(&k_alarm,  nu));
}

// Geeft alleen true op het moment van indrukken, en pas als de knop
// 20 ms rustig is. Zo telt een denderende knop niet als 5 keer drukken.
bool knop_gedrukt(KNOP_STRUCT *k, uint32_t nu)
{
    bool ruw = !gpio_get(k->pin);
    if( ruw != k->ruw ) { k->ruw = ruw; k->sinds_ms = nu; }
    if( ruw != k->stabiel && nu - k->sinds_ms >= DENDER_MS ) {
        k->stabiel = ruw;
        return ruw;
    }
    return false;
}

// Zelfde knop nog een keer = weer uit. Links en rechts kunnen nooit
// samen aan. Alarm aan of uit zet de richting altijd uit.
void verwerk_knoppen(bool links, bool rechts, bool alarm_knop)
{
    if( links )  richting = (richting == RICHTING_LINKS)  ? RICHTING_UIT : RICHTING_LINKS;
    if( rechts ) richting = (richting == RICHTING_RECHTS) ? RICHTING_UIT : RICHTING_RECHTS;
    if( alarm_knop ) {
        alarm = !alarm;
        richting = RICHTING_UIT;
    }
}


/* ---------------- Zenden ---------------- */

// Bericht: data[0] = de stand, data[1] = teller die elke keer 1 ophoogt
void zend_status(uint32_t nu)
{
    uint8_t status = status_byte();
    bool gewijzigd = (status != vorige_status);

    if( gewijzigd || nu - t_zend >= CAN_CYCLUS_RICHTING_ALARM_MS ) {
        CAN_DATA_FRAME_STRUCT frame;
        frame.id = CAN_ID_RICHTING_ALARM;
        frame.datalen = CAN_DLC_RICHTING_ALARM;
        frame.data[0] = status;
        frame.data[1] = alive;

        if( can_tx_extended_data_frame(&frame) ) {
            zend_mislukt++;
        } else {
            alive++;
            aantal_verzonden++;
            zend_mislukt = 0;
        }

        if( gewijzigd ) {
            printf("[%6lu ms] stand: %-6s -> ", (unsigned long)nu, status_tekst(status));
            debug_dataframe(&frame);
        }
        vorige_status = status;
        t_zend = nu;
    }
}

uint8_t status_byte(void)
{
    uint8_t b = 0;
    if( richting == RICHTING_LINKS )  b |= BIT_LINKS;
    if( richting == RICHTING_RECHTS ) b |= BIT_RECHTS;
    if( alarm )                       b |= BIT_ALARM;
    return b;
}


/* ---------------- Ontvangen ---------------- */

// Wordt vanuit de interrupt aangeroepen: alleen onthouden, niet printen
void on_can_rx(CAN_DATA_FRAME_STRUCT *frame)
{
    if( (frame->id & CAN_MASK_BEIDE_GROEPEN) == CAN_ID_ACHTERLICHT_BASIS && frame->datalen >= 2 ) {
        achterlicht_defect = frame->data[1];
        t_achterlicht = to_ms_since_boot(get_absolute_time());
        achterlicht_gezien = true;
    } else if( frame->id == CAN_ID_RICHTING_ALARM ) {
        eigen_terug++;      // alleen in loopback
    }
}

void on_can_err(CAN_ERR_FRAME_STRUCT *err)
{
    laatste_err = *err;
    err_nieuw = true;
}


/* ---------------- Verklikkers ---------------- */

// Knipperen op 1,5 Hz. Meldt het achterlicht een kapotte lamp,
void stuur_verklikkers(uint32_t nu)
{
    uint8_t status = status_byte();
    bool achterlicht_actief = achterlicht_gezien && !can_timeout(nu, t_achterlicht, CAN_CYCLUS_ACHTERLICHT_MS);

    bool fase = (nu / KNIPPER_HALF_MS) % 2 == 0;
    bool snel = (nu / (KNIPPER_HALF_MS / 2)) % 2 == 0;
    bool kapot_l = achterlicht_actief && (achterlicht_defect & 0x01);
    bool kapot_r = achterlicht_actief && (achterlicht_defect & 0x02);

    bool l = (kapot_l ? snel : fase) && (status & (BIT_LINKS  | BIT_ALARM));
    bool r = (kapot_r ? snel : fase) && (status & (BIT_RECHTS | BIT_ALARM));
    leds(l, r);
}

void leds(bool l, bool r)
{
    gpio_put(PIN_LED_LINKS, l);
    gpio_put(PIN_LED_RECHTS, r);
}


/* ---------------- Bewaking ---------------- */

void bewaak_bus(uint32_t nu)
{
    if( err_nieuw ) {
        err_nieuw = false;
        debug_errframe(&laatste_err);
    }

    // Elke seconde een regel in de monitor, zodat je ziet dat alles loopt
    if( nu - t_fout >= FOUT_CHECK_MS ) {
        CAN_ERR_FRAME_STRUCT err;
        can_read_errors(&err);
        bool achterlicht_actief = achterlicht_gezien && !can_timeout(nu, t_achterlicht, CAN_CYCLUS_ACHTERLICHT_MS);

        printf("[%6lu ms] stand: %-6s | 0x%.3X verzonden: %lu | eigen terug: %lu | achterlicht: %s | TEC=%u REC=%u\n",
               (unsigned long)nu, status_tekst(status_byte()), CAN_ID_RICHTING_ALARM,
               (unsigned long)aantal_verzonden, (unsigned long)eigen_terug,
               achterlicht_actief ? "ontvangen" : "geen",
               err.rTEC, err.rREC);

        // Blijven de zendbuffers vol, dan hangt er waarschijnlijk niemand anders aan de bus
        if( zend_mislukt > 10 ) {
            printf("Zendbuffers vol, geen ACK? (TEC=%u)\n", err.rTEC);
        }
        if( err.rEFLG & TXBO ) {
            printf("BUS-OFF, herstart\n");
            can_init(can_mode);
        }
        t_fout = nu;
    }
}


/* ---------------- Debug ---------------- */

const char *status_tekst(uint8_t b)
{
    if( b & BIT_ALARM )  return "ALARM";
    if( b & BIT_LINKS )  return "LINKS";
    if( b & BIT_RECHTS ) return "RECHTS";
    return "UIT";
}

void debug_dataframe(CAN_DATA_FRAME_STRUCT *frame)
{
    printf("[DATAFRAME] ID: 0x%.3X LEN: %.2d DATA:", (unsigned int)frame->id, frame->datalen);
    for(uint8_t idx = 0; idx < frame->datalen; idx++) {
        printf(" 0x%.2X", frame->data[idx]);
    }
    printf("\n");
}

void debug_errframe(CAN_ERR_FRAME_STRUCT *err)
{
    printf("*********** MCP2515 ERROR *************\n");
    printf("REC    : 0x%.2X\n", err->rREC);
    printf("TEC    : 0x%.2X\n", err->rTEC);
    printf("EFLG   : 0x%.2X%s\n", err->rEFLG,
           (err->rEFLG & TXBO) ? "  (bus-off)" :
           (err->rEFLG & TXEP) ? "  (error passive)" : "");
    printf("CANINTF: 0x%.2X\n", err->rCANINTF);
}
