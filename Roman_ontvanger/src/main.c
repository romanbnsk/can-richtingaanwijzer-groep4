/*
 * Project  : CAN-bus richtingaanwijzer en alarmlichten
 * Groep    : 4
 * Auteurs  : Roman Boulba en Ian den Biggelaar
 * Versie   : 5.6
 * Bestand  : main.c
 * Functie  : Hoofdprogramma van de zender en de ontvangers.
 */
// Zender en ontvangers gebruiken dit bestand allemaal. In node_config.h staat
// welke rol deze Pico heeft. De hoofdlus wacht nergens op: elke ronde leest hij
// de bus, bepaalt of er storing is, en werkt lampen en berichten bij.
#include <stdio.h>
#include "pico/stdlib.h"
#include "hardware/gpio.h"
#include "hardware/sync.h"
#include "mcp2515_regs.h"
#include "node_config.h"
#include "can_start.h"
#if ZENDER
#include "richting.h"
#endif

static volatile Bewaking binnen;
static volatile uint8_t foutvlag;
static volatile uint32_t geldig;
static uint32_t vangnet;
static uint32_t spi_fouten;
#define EFLG_TXBO   0x20u   // bus-off
#define VANGNET_MS  5u
#define LOG_MS      1000u

static void ontvangst(CAN_DATA_FRAME_STRUCT *f) {
    Bewaking b = binnen;
    if (verwerk(&b,f,to_ms_since_boot(get_absolute_time()),ZENDER)) {
        binnen = b;
        geldig++;
    }
}
static void busfout(CAN_ERR_FRAME_STRUCT *f) { foutvlag = f->rEFLG; }

// Elke 5 ms kijken we of de MCP2515 nog een bericht heeft na een gemiste interrupt.
// Bij een SPI-storing slaan we dit over, want dan lezen we alleen onzin.
static Bewaking lees_bus(uint32_t nu, bool spi_ok) {
    static uint32_t laatste;
    uint32_t irq = save_and_disable_interrupts();
    if (spi_ok && nu-laatste >= VANGNET_MS) {
        laatste = nu;
        if (mcp2515_read_register(CANINTF) & (RX0IF|RX1IF|ERRIF|MERRF)) {
            mcp2515_callback(MCP_INT_PIN,GPIO_IRQ_EDGE_FALL);
            vangnet++;
        }
    }
    Bewaking b = binnen;
    restore_interrupts(irq);
    return b;
}

#if ZENDER || TERUGMELDING
static uint32_t buffer_vol;
static void verstuur(uint32_t nu, uint8_t status) {
    static uint32_t laatste, poging;
    static uint8_t vorige, teller;
    static bool gestart, geprobeerd;
    const unsigned cyclus = ZENDER ? CAN_CYCLUS_RICHTING_ALARM_MS : TERUG_MS;
    // Een wijziging mag eerder de bus op, met minstens 20 ms tussen twee pogingen.
    if (geprobeerd && nu-poging < CAN_MIN_TUSSENTIJD_MS) return;
    if (gestart && status == vorige && nu-laatste < cyclus) return;
    CAN_DATA_FRAME_STRUCT f = {0};
    f.id = ZENDER ? CAN_ID_RICHTING_ALARM : CAN_ID_RICHTING_ALARM_TERUG;
    f.datalen = ZENDER ? CAN_DLC_RICHTING_ALARM : TERUG_LENGTE;
    f.data[0] = status;
    f.data[f.datalen-1] = teller;
    geprobeerd = true;
    poging = nu;
    if (can_tx_extended_data_frame(&f)) {
        buffer_vol++;
        return;
    }
    // Pas doortellen als het bericht in de zendbuffer staat.
    teller++;
    gestart = true;
    laatste = nu;
    vorige = status;
}
#endif

#if !ZENDER
static void lampen(uint32_t nu, uint8_t stand, bool fout) {
    static uint32_t begin;
    static uint8_t vorige;
    uint8_t patroon = lampstatus(stand,fout);
    // Een herhaling van dezelfde stand laat het knipperritme doorlopen.
    if (patroon != vorige) { begin = nu; vorige = patroon; }
    bool aan = lichtfase(nu-begin,fout);
    gpio_put(LED_LINKS_PIN,aan && (patroon & LAMP_LINKS));
    gpio_put(LED_RECHTS_PIN,aan && (patroon & LAMP_RECHTS));
}
#endif

int main(void) {
    stdio_init_all();
#if ZENDER
    richting_init();
#else
    gpio_init(LED_LINKS_PIN);  gpio_set_dir(LED_LINKS_PIN,GPIO_OUT);  gpio_put(LED_LINKS_PIN,0);
    gpio_init(LED_RECHTS_PIN); gpio_set_dir(LED_RECHTS_PIN,GPIO_OUT); gpio_put(LED_RECHTS_PIN,0);
#endif
    gpio_init(MCP_INT_PIN); gpio_set_dir(MCP_INT_PIN,GPIO_IN);
    can_set_rx_handler(ontvangst);
    can_set_err_handler(busfout);
    // De zender verwacht 0x211. Beide ontvangers luisteren naar 0x111.
    can_set_filter(ZENDER ? CAN_ID_RICHTING_ALARM_TERUG :
                   CAN_ID_RICHTING_ALARM,CAN_MASK_EXACT);
    binnen.tijd = to_ms_since_boot(get_absolute_time());
    bool spi_ok = can_start();
    uint32_t irq = save_and_disable_interrupts();
    if (!binnen.gezien) binnen.tijd = to_ms_since_boot(get_absolute_time());
    restore_interrupts(irq);
    bool oud = false;
    uint32_t logtijd = 0;
    while (true) {
        uint32_t nu = to_ms_since_boot(get_absolute_time());
        Bewaking b = lees_bus(nu,spi_ok);
        nu = to_ms_since_boot(get_absolute_time());
        bool fout = storing(b,nu,ZENDER);
#if ZENDER
        richting_update(nu);
        richting_leds_update(nu);
        if (spi_ok) verstuur(nu,richting_can_byte() | (fout ? COMM_STORING : 0));
#else
        lampen(nu,b.status,fout);
#if TERUGMELDING
        if (spi_ok) verstuur(nu,lampstatus(b.status,fout));
#endif
#endif
        if (fout != oud || nu-logtijd >= LOG_MS) {
            printf("%s v" VERSIE " %lu ms | %s | RX %02X teller %u | laatste EFLG %02X\n",
                   NAAM,(unsigned long)nu,fout ? "STORING" : b.gezien ? "OK" : "WACHT",
                   b.status,b.teller,foutvlag);
            // Houd de interrupt kort door de fouttellers hier uit te lezen.
            uint8_t tec = mcp2515_read_register(TEC);
            uint8_t rec = mcp2515_read_register(REC);
            uint8_t eflg = mcp2515_read_register(EFLG);
            printf("Geldig=%lu vangnet=%lu TEC=%u REC=%u EFLG=%02X\n",
                   (unsigned long)geldig, (unsigned long)vangnet, tec, rec, eflg);
#if ZENDER || TERUGMELDING
            if (buffer_vol) printf("Mislukte bufferplaatsingen sinds start: %lu\n",
                                   (unsigned long)buffer_vol);
#endif
            // Elke seconde controleren we de module. Reageert hij niet of is hij
            // herstart, dan stellen we hem opnieuw in tot de verbinding terug is.
            if (nu-logtijd >= LOG_MS && (!spi_ok || !mcp2515_in_orde())) {
                spi_fouten++;
                spi_ok = can_herstel();
                printf("FOUT SPI: MCP2515 %s (storing %lu)\n",
                       spi_ok ? "opnieuw ingesteld, we gaan verder" : "reageert niet, volgende poging over 1 s",
                       (unsigned long)spi_fouten);
            } else if (nu-logtijd >= LOG_MS && (eflg & EFLG_TXBO)) {
                // Alleen een echte bus-off herstart de controller. De timeout blijft lopen.
                printf("Bus-off, MCP2515 opnieuw initialiseren\n");
                spi_ok = can_herstel();
            }
            oud = fout; logtijd = nu;
        }
    }
}
