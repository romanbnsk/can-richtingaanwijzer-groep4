// Groep 4, versie 5.3. Besturing op basis van Roman en Ian v5.2.
#include <stdio.h>
#include "pico/stdlib.h"
#include "hardware/gpio.h"
#include "hardware/sync.h"
#include "mcp2515_regs.h"
#include "node_config.h"
#if ZENDER
#include "richting.h"
#endif

static volatile Bewaking binnen;
static volatile uint8_t foutvlag;

static void ontvangst(CAN_DATA_FRAME_STRUCT *f) {
    Bewaking b = binnen;
    if (verwerk(&b,f,to_ms_since_boot(get_absolute_time()),ZENDER)) binnen = b;
}
static void busfout(CAN_ERR_FRAME_STRUCT *f) { foutvlag = f->rEFLG; }

// Eén consistente kopie uit de interrupt. Controleer ook een gemiste INT-flank.
static Bewaking lees_bus(uint32_t nu) {
    static uint32_t laatste;
    uint32_t irq = save_and_disable_interrupts();
    if (nu-laatste >= 5) {
        laatste = nu;
        if (mcp2515_read_register(CANINTF) & (RX0IF|RX1IF|ERRIF|MERRF))
            mcp2515_callback(21,GPIO_IRQ_EDGE_FALL);
    }
    Bewaking b = binnen;
    restore_interrupts(irq);
    return b;
}

#if ZENDER || TERUGMELDING
static void verstuur(uint32_t nu, uint8_t status) {
    static uint32_t laatste, poging;
    static uint8_t vorige, teller;
    static bool gestart, geprobeerd;
    const unsigned cyclus = ZENDER ? CAN_CYCLUS_RICHTING_ALARM_MS : TERUG_MS;
    if (geprobeerd && nu-poging < CAN_MIN_TUSSENTIJD_MS) return;
    if (gestart && status == vorige && nu-laatste < cyclus) return;
    CAN_DATA_FRAME_STRUCT f = {0};
    f.id = ZENDER ? CAN_ID_RICHTING_ALARM : CAN_ID_RICHTING_ALARM_TERUG;
    f.datalen = ZENDER ? CAN_DLC_RICHTING_ALARM : 3;
    f.data[0] = status;
    f.data[f.datalen-1] = teller;
    geprobeerd = true;
    poging = nu;
    if (can_tx_extended_data_frame(&f)) return;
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
    if (patroon != vorige) { begin = nu; vorige = patroon; }
    bool aan = lichtfase(nu-begin,fout);
    gpio_put(14,aan && (patroon & 0x04));
    gpio_put(15,aan && (patroon & 0x08));
}
#endif

int main(void) {
    stdio_init_all();
#if ZENDER
    richting_init();
#else
    for (unsigned p=14;p<=15;p++) {
        gpio_init(p); gpio_set_dir(p,GPIO_OUT); gpio_put(p,0);
    }
#endif
    gpio_init(21); gpio_set_dir(21,GPIO_IN);
    can_set_rx_handler(ontvangst);
    can_set_err_handler(busfout);
    can_set_filter(ZENDER ? CAN_ID_RICHTING_ALARM_TERUG :
                   CAN_ID_RICHTING_ALARM,CAN_MASK_EXACT);
    binnen.tijd = to_ms_since_boot(get_absolute_time());
    can_init(REQOP_NORMAL);
    uint32_t irq = save_and_disable_interrupts();
    if (!binnen.gezien) binnen.tijd = to_ms_since_boot(get_absolute_time());
    restore_interrupts(irq);
    bool oud = false;
    uint32_t logtijd = 0;
    while (true) {
        uint32_t nu = to_ms_since_boot(get_absolute_time());
        Bewaking b = lees_bus(nu);
        nu = to_ms_since_boot(get_absolute_time());
        bool fout = storing(b,nu,ZENDER);
#if ZENDER
        richting_update(nu);
        richting_leds_update(nu);
        verstuur(nu,richting_can_byte() | (fout ? COMM_STORING : 0));
#else
        lampen(nu,b.status,fout);
#if TERUGMELDING
        verstuur(nu,lampstatus(b.status,fout));
#endif
#endif
        if (fout != oud || nu-logtijd >= 1000) {
            printf("%s %lu ms | %s | RX %02X teller %u | laatste EFLG %02X\n",
                   NAAM,(unsigned long)nu,fout ? "STORING" : b.gezien ? "OK" : "WACHT",
                   b.status,b.teller,foutvlag);
            oud = fout; logtijd = nu;
        }
    }
}
