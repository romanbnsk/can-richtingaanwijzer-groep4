/* *************************************************

CAN-node richtingaanwijzer / alarmlichten (groep 4)

Onze groep heeft een zender en een ontvanger. De zender leest drie
knoppen (links, rechts, alarm) en zet de stand elke 500 ms op de bus.
De ontvanger luistert naar dat bericht en laat de lampjes op 1,5 Hz
knipperen. Hoort hij de zender niet meer, dan gaan de alarmlichten aan.

Het is een en hetzelfde programma voor allebei. Bovenin main.h zet je
met KNOPPEN_AAN of deze Pico de zender (knoppen) of de ontvanger
(lampjes) is.

Hoe je dit bestand leest: main() hieronder is de hoofdlus en roept steeds
dezelfde kleine functies aan, in deze volgorde: knoppen lezen, de stand
zenden, berichten ophalen, de lampjes laten knipperen en de bus bewaken.
Elke functie staat verderop met een eigen kopje. Zo lees je van boven
naar beneden gewoon wat er gebeurt.

Wat er in de loop van het project veranderd is:
v1.0  12-11-2026  Eerste werkende versie.
v2.0  19-11-2026  Overgestapt op de opzet uit de les: binnenkomende
                  berichten komen nu via een callback binnen.
v3.0  26-11-2026  De ID's en de 500 ms-cyclus van de klasafspraak
                  overgenomen.
v3.1  26-11-2026  De grote hoofdlus opgeknipt in kleine functies, zodat
                  het beter te lezen is.
v4.0  03-12-2026  Overgestapt op can_matrix.h van de klas, met de langere
                  (29-bits) ID's.
v5.0  10-12-2026  De driver en afspraken van het GitHub-basisproject
                  (basis 2.0) erin gezet, het filter aangezet, en er een
                  programma van gemaakt dat zowel zender als ontvanger
                  kan zijn.
v5.2  10-12-2026  Een vangnet toegevoegd: als de interrupt een bericht
                  mist, halen we het zelf alsnog op.
v5.3  31-12-2026  Hardwarefilter standaard aan en strengere controle op
                  binnengekomen berichten (juiste lengte, geen onmogelijke
                  links+rechts). Valt de zender weg, dan knipperen de
                  alarmlichten met een dubbele puls als storingssignaal.

***************************************************/

#include "main.h"

static KNOP_STRUCT k_links  = { .pin = PIN_BTN_LINKS  };
static KNOP_STRUCT k_rechts = { .pin = PIN_BTN_RECHTS };
static KNOP_STRUCT k_alarm  = { .pin = PIN_BTN_ALARM  };

// De stand van de schakelaar (alleen als zender)
static RICHTING_ENUM richting = RICHTING_UIT;
static bool alarm = false;

static uint8_t  can_mode;
static uint8_t  alive = 0;
static uint8_t  vorige_status = 0xFF;   // zodat het eerste bericht altijd gaat
static uint32_t t_zend = 0;
static uint32_t aantal_verzonden = 0;
static uint32_t zend_mislukt = 0;

// Laatste bericht dat door het filter kwam. Wordt in de interrupt
// aangepast, daarom volatile.
static volatile bool     ontv_gezien = false;
static volatile uint8_t  ontv_data0 = 0;
static volatile uint8_t  ontv_data1 = 0;
static volatile uint8_t  ontv_alive = 0;
static volatile uint32_t t_ontv = 0;
static volatile uint32_t aantal_ontvangen = 0;
static volatile uint32_t aantal_bus = 0;       // alles wat binnenkomt (BUS_MONITOR)
static volatile uint32_t laatste_id = 0;
static uint32_t aantal_vangnet = 0;          // keren dat het vangnet iets ophaalde
static volatile bool     err_nieuw = false;
static CAN_ERR_FRAME_STRUCT laatste_err;

static uint32_t t_fout = 0;


int main() {

    init_hardware();
    init_can();

    // Het hart van het programma. Deze lus draait eindeloos en loopt elke
    // ronde hetzelfde rijtje stappen af; samen zijn ze in een fractie van een
    // seconde klaar. 'nu' is de tijd sinds opstarten in milliseconden, waarmee
    // we overal de tijd bijhouden zonder te wachten (dus zonder sleep).
    while (true) {
        uint32_t nu = to_ms_since_boot(get_absolute_time());

        if( KNOPPEN_AAN ) {
            lees_knoppen(nu);       // welke knop is ingedrukt?
            zend_status(nu);        // stand op de bus zetten
        }
        haal_berichten_op(nu);      // vangnet als de interrupt een bericht mist
        stuur_lampjes(nu);          // lampjes laten knipperen
        if( !KNOPPEN_AAN && TERUGMELDING_AAN ) {
            zend_terugmelding(nu);  // stand van de lampjes terug naar de zender
        }
        bewaak_bus(nu);             // gaat er iets mis op de bus?
    }
}


/* ---------------- Opstarten ---------------- */

void init_hardware(void)
{
    stdio_init_all();

    if( KNOPPEN_AAN ) {
        KNOP_STRUCT *knoppen[] = { &k_links, &k_rechts, &k_alarm };
        for(int i = 0; i < 3; i++) {
            gpio_init(knoppen[i]->pin);
            gpio_set_dir(knoppen[i]->pin, GPIO_IN);
            gpio_pull_up(knoppen[i]->pin);
        }
    }
    gpio_init(PIN_LED_LINKS);  gpio_set_dir(PIN_LED_LINKS,  GPIO_OUT);
    gpio_init(PIN_LED_RECHTS); gpio_set_dir(PIN_LED_RECHTS, GPIO_OUT);

    // Even beide lampjes aan, dan zie je dat de Pico draait
    leds(1, 1); sleep_ms(1000); leds(0, 0);

    // Wacht max. 2 s op de seriele monitor, anders missen we de eerste regels
    for(int i = 0; i < 20 && !stdio_usb_connected(); i++) sleep_ms(100);

    printf("\n=== Richtingaanwijzer/Alarmlichten v5.3, groep %d, %s ===\n",
           CAN_GROEP, KNOPPEN_AAN ? "ZENDER (knoppen)" : "ONTVANGER (lampjes)");
    if( KNOPPEN_AAN ) {
        printf("Zendt 0x%.3X elke %d ms, filter laat alleen 0x%.3X door\n",
               CAN_ID_RICHTING_ALARM, CAN_CYCLUS_RICHTING_ALARM_MS, ONTVANG_ID);
    } else {
        printf("Filter laat alleen 0x%.3X door, terugmelding %s\n",
               ONTVANG_ID, TERUGMELDING_AAN ? "aan (0x211)" : "uit");
    }
}

void init_can(void)
{
    // Pico 2: de INT-pin eerst als ingang instellen, anders komt de interrupt nooit
    gpio_init(MCP_INT_PIN);
    gpio_set_dir(MCP_INT_PIN, GPIO_IN);

    can_set_rx_handler(&on_can_rx);
    can_set_err_handler(&on_can_err);

    // Filter voor can_init(), anders staat hij er niet in
    if( !BUS_MONITOR ) {
        can_set_filter(ONTVANG_ID, CAN_MASK_EXACT);
    }

    can_mode = TEST_LOOPBACK ? REQOP_LOOPBACK : REQOP_NORMAL;
    can_init(can_mode);
    if( (mcp2515_read_register(CANSTAT) & 0xE0) != can_mode ) {
        fout_stop(1, "MCP2515 reageert niet via SPI");
    }
    printf("Mode: %s, matrix %s, %s\n\n", TEST_LOOPBACK ? "LOOPBACK" : "NORMAL", CAN_MATRIX_VERSIE,
           BUS_MONITOR ? "BUS MONITOR (filter uit)" : "filter aan");

    // 2x kort knipperen: CAN is klaar
    leds(1, 1); sleep_ms(100); leds(0, 0); sleep_ms(100);
    leds(1, 1); sleep_ms(100); leds(0, 0);
}

// Hier kom je niet meer uit. De lampjes knipperen het foutnummer.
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


/* ---------------- Knoppen (zender) ---------------- */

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


/* ---------------- Zenden (zender) ---------------- */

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

// De MCP2515 vangt de berichten voor ons op. Zodra er eentje klaarstaat,
// trekt hij de INT-lijn laag en springt de functie hieronder meteen aan.
// In zo'n interrupt wil je zo kort mogelijk blijven: we onthouden alleen
// snel de laatste waarden. Het printen en de rest doen we rustig later in
// de hoofdlus, zodat we nooit een nieuw bericht missen.

// Wordt vanuit de interrupt aangeroepen: alleen onthouden, niet printen.
// Door het filter komt hier alleen ONTVANG_ID binnen.
void on_can_rx(CAN_DATA_FRAME_STRUCT *frame)
{
    aantal_bus++;
    laatste_id = frame->id;

    // Alleen ons eigen bericht met precies de afgesproken lengte (2 bytes).
    if( frame->id != ONTVANG_ID || frame->datalen != CAN_DLC_RICHTING_ALARM ) return;

    // Een richtingaanwijzer kan niet links en rechts tegelijk aan hebben.
    // Geldig is dus alleen: uit, links, rechts of alarm. Zit er iets anders
    // in (links en rechts samen, of een bit dat we niet gebruiken), dan is
    // het onzin (ruis of een fout) en negeren we het bericht.
    uint8_t stand = frame->data[0];
    if( ((stand & BIT_LINKS) && (stand & BIT_RECHTS))
        || (stand & ~(BIT_LINKS | BIT_RECHTS | BIT_ALARM)) ) return;

    uint8_t nieuwe_alive = frame->data[frame->datalen - 1];

    // Alive-teller niet veranderd? Dan hangt de zender. Niet meetellen,
    // dan volgt vanzelf de timeout.
    if( ontv_gezien && !can_alive_ok(nieuwe_alive, ontv_alive) ) return;

    ontv_data0 = frame->data[0];
    ontv_data1 = frame->data[1];
    ontv_alive = nieuwe_alive;
    t_ontv = to_ms_since_boot(get_absolute_time());
    ontv_gezien = true;
    aantal_ontvangen++;
}

void on_can_err(CAN_ERR_FRAME_STRUCT *err)
{
    laatste_err = *err;
    err_nieuw = true;
}

// Komt het bericht nog binnen? Weg na 3x de cyclustijd.
static bool ontvangst_actief(uint32_t nu)
{
    uint32_t cyclus = KNOPPEN_AAN ? TERUG_CYCLUS_MS : CAN_CYCLUS_RICHTING_ALARM_MS;
    return ontv_gezien && !can_timeout(nu, t_ontv, cyclus);
}


// Vangnet. Normaal haalt de interrupt op INT (GP21) de berichten op. Mist die
// een flank, of werkt de INT-draad niet, dan blijven de berichten in de chip
// staan. Daarom kijken we elke 5 ms zelf via SPI of er iets klaarstaat.
void haal_berichten_op(uint32_t nu)
{
    static uint32_t t_vorige = 0;
    if( nu - t_vorige < 5 ) return;
    t_vorige = nu;

    uint32_t irq = save_and_disable_interrupts();
    if( mcp2515_read_register(CANINTF) & (RX0IF | RX1IF | ERRIF | MERRF) ) {
        mcp2515_callback(MCP_INT_PIN, GPIO_IRQ_EDGE_FALL);
        aantal_vangnet++;
    }
    restore_interrupts(irq);
}


/* ---------------- Lampjes ---------------- */

// Welke stand moeten de lampjes laten zien?
// Zender: de eigen knoppen. Ontvanger: wat de zender stuurt.
// Valt de zender weg nadat hij er eerst wel was, dan de veilige
// toestand: alarmlichten aan.
uint8_t lampen_stand(uint32_t nu)
{
    if( KNOPPEN_AAN ) return status_byte();
    if( ontvangst_actief(nu) ) return ontv_data0;
    if( ontv_gezien ) return BIT_ALARM;
    return 0;
}

// Knipperen op 1,5 Hz. Bij een nieuwe stand meteen beginnen met 'aan',
// dan zie je direct reactie. Meldt de ontvanger een kapotte lamp,
// dan knippert die kant 2x zo snel, net als in een auto.
void stuur_lampjes(uint32_t nu)
{
    static uint8_t  vorige_stand = 0;
    static uint32_t t_start = 0;

    uint8_t stand = lampen_stand(nu);
    if( stand != vorige_stand ) {
        t_start = nu;
        if( !KNOPPEN_AAN ) {
            printf("[%6lu ms] lampjes: %-6s%s\n", (unsigned long)nu, status_tekst(stand),
                   (ontv_gezien && !ontvangst_actief(nu)) ? "  (zender weg: veilige stand)" : "");
        }
        vorige_stand = stand;
    }

    uint32_t looptijd = nu - t_start;
    bool fase = (looptijd / KNIPPER_HALF_MS) % 2 == 0;
    bool snel = (looptijd / (KNIPPER_HALF_MS / 2)) % 2 == 0;

    // Zender onbereikbaar: storingsknippering zoals sommige automerken.
    // De uit-tijd blijft gelijk, maar de aan-tijd knippen we in drieen:
    // 111 ms aan, 111 ms uit, 111 ms aan. Zo lijken de lampen sneller en
    // onregelmatiger te knipperen, als teken dat er iets mis is.
    if( !KNOPPEN_AAN && ontv_gezien && !ontvangst_actief(nu) ) {
        uint32_t t = looptijd % (2 * KNIPPER_HALF_MS);
        uint32_t deel = KNIPPER_HALF_MS / 3;
        fase = (t < deel) || (t >= 2 * deel && t < 3 * deel);
    }

    bool kapot_l = KNOPPEN_AAN && ontvangst_actief(nu) && (ontv_data1 & LAMP_LINKS);
    bool kapot_r = KNOPPEN_AAN && ontvangst_actief(nu) && (ontv_data1 & LAMP_RECHTS);

    bool l = (kapot_l ? snel : fase) && (stand & (BIT_LINKS  | BIT_ALARM));
    bool r = (kapot_r ? snel : fase) && (stand & (BIT_RECHTS | BIT_ALARM));
    leds(l, r);
}

// Ontvanger: elke seconde (en direct bij een wijziging) laten weten
// welke lampjes aan staan. Byte 1 (kapot) is 0: er zit geen meting in.
void zend_terugmelding(uint32_t nu)
{
    static uint32_t t_terug = 0;
    static uint8_t  vorige = 0xFF;
    static uint8_t  terug_alive = 0;

    uint8_t stand = lampen_stand(nu);
    uint8_t lampen = 0;
    if( stand & (BIT_LINKS  | BIT_ALARM) ) lampen |= LAMP_LINKS;
    if( stand & (BIT_RECHTS | BIT_ALARM) ) lampen |= LAMP_RECHTS;
    if( stand & BIT_ALARM )                lampen |= LAMP_ALARM;
    if( ontv_gezien && !ontvangst_actief(nu) ) lampen |= LAMP_VEILIGE_STAND;

    bool gewijzigd = (lampen != vorige);
    if( nu - t_terug >= TERUG_CYCLUS_MS
        || (gewijzigd && nu - t_terug >= CAN_MIN_TUSSENTIJD_MS) ) {
        CAN_DATA_FRAME_STRUCT frame;
        frame.id = CAN_ID_RICHTING_ALARM_TERUG;
        frame.datalen = TERUG_DLC;
        frame.data[0] = lampen;
        frame.data[1] = 0;
        frame.data[2] = terug_alive;
        if( can_tx_extended_data_frame(&frame) == 0 ) {
            terug_alive++;
            aantal_verzonden++;
        }
        vorige = lampen;
        t_terug = nu;
    }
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
        uint8_t tec  = mcp2515_read_register(TEC);
        uint8_t rec  = mcp2515_read_register(REC);
        uint8_t eflg = mcp2515_read_register(EFLG);

        if( KNOPPEN_AAN ) {
            bool terug = ontvangst_actief(nu);
            printf("[%6lu ms] zender | stand: %-6s | 0x%.3X verzonden: %lu | terugmelding: %s | kapot: %s%s | TEC=%u REC=%u\n",
                   (unsigned long)nu, status_tekst(status_byte()), CAN_ID_RICHTING_ALARM,
                   (unsigned long)aantal_verzonden,
                   terug ? "ontvangen" : "geen",
                   (terug && (ontv_data1 & LAMP_LINKS))  ? "L" : "-",
                   (terug && (ontv_data1 & LAMP_RECHTS)) ? "R" : "-",
                   tec, rec);
        } else {
            printf("[%6lu ms] ontvanger | 0x%.3X ontvangen: %lu | zender: %s | lampjes: %-6s | TEC=%u REC=%u",
                   (unsigned long)nu, ONTVANG_ID, (unsigned long)aantal_ontvangen,
                   ontvangst_actief(nu) ? "actief" : (ontv_gezien ? "WEG" : "nog niet gezien"),
                   status_tekst(lampen_stand(nu)), tec, rec);
            if( BUS_MONITOR ) {
                printf(" | bus: %lu frames, laatste ID 0x%.3lX", (unsigned long)aantal_bus,
                       (unsigned long)laatste_id);
            }
            printf(" | INT=%d vangnet=%lu", gpio_get(MCP_INT_PIN), (unsigned long)aantal_vangnet);
            printf("\n");
        }

        // Blijven de zendbuffers vol, dan hangt er waarschijnlijk niemand anders aan de bus
        if( zend_mislukt > 10 ) {
            printf("Zendbuffers vol, geen ACK? (TEC=%u)\n", tec);
        }
        if( eflg & EFLG_TXBO ) {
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
           (err->rEFLG & EFLG_TXBO) ? "  (bus-off)" :
           (err->rEFLG & EFLG_TXEP) ? "  (error passive)" : "");
    printf("CANINTF: 0x%.2X\n", err->rCANINTF);
}
