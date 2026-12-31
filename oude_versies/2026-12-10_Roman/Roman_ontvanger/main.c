#include <stdio.h>
#include "pico/stdlib.h"
#include "hardware/spi.h"
#include "hardware/sync.h"
#include "mcp2515_regs.h"
#include "mcp2515.h"

// =====================================================
// 1. CAN-INSTELLINGEN
// =====================================================

#define NODE_NAAM       "Roman - Ontvanger"
#define CAN_GROEP       2

#include "can_matrix.h"

#define ONTVANG_ID      CAN_ID_RICHTING_ALARM
#define ONTVANG_MASKER  CAN_MASK_EXACT

// =====================================================
// 2. GPIO-INSTELLINGEN
// =====================================================

#define LED_LINKS       14
#define LED_RECHTS      15
#define MCP_INT_PIN     21

#define KNIPPER_TIJD_MS 500
#define TIMEOUT_MS      1500

// =====================================================
// 3. VARIABELEN
// =====================================================

static volatile bool nieuw_bericht = false;
static volatile uint8_t status_byte = 0;
static volatile uint8_t alive_counter = 0;

// =====================================================
// 4. CAN-ONTVANGSTFUNCTIE
// =====================================================

void on_can_rx(CAN_DATA_FRAME_STRUCT *frame)
{
    // Alleen berichten van onze eigen zender verwerken
    if (frame->id == ONTVANG_ID &&
        frame->datalen == CAN_DLC_RICHTING_ALARM)
    {
        status_byte = frame->data[0];
        alive_counter = frame->data[1];

        nieuw_bericht = true;
    }
}

// =====================================================
// 5. HOOFDPROGRAMMA
// =====================================================

int main(void)
{
    // USB-seriele communicatie starten
    stdio_init_all();
    sleep_ms(2000);

    // Linkerled instellen
    gpio_init(LED_LINKS);
    gpio_set_dir(LED_LINKS, GPIO_OUT);
    gpio_put(LED_LINKS, 0);

    // Rechterled instellen
    gpio_init(LED_RECHTS);
    gpio_set_dir(LED_RECHTS, GPIO_OUT);
    gpio_put(LED_RECHTS, 0);

    // MCP2515 interrupt instellen
    gpio_init(MCP_INT_PIN);
    gpio_set_dir(MCP_INT_PIN, GPIO_IN);

    // Ontvangstfunctie registreren
    can_set_rx_handler(&on_can_rx);

    // Hardwarefilter instellen
    can_set_filter(ONTVANG_ID, ONTVANG_MASKER);

    // CAN-controller starten
    can_init(REQOP_NORMAL);

    // Opstartinformatie
    printf("\n================================\n");
    printf("CAN ONTVANGER - ROMAN\n");
    printf("================================\n");

    printf("CAN-groep: %d\n", CAN_GROEP);

    printf("Ontvangst-ID: 0x%03lX\n",
           (unsigned long)ONTVANG_ID);

    printf("CAN-bitrate: %d bit/s\n", CAN_BITRATE);
    printf("Wachten op CAN-berichten...\n");

    // Lokale variabelen
    bool links = false;
    bool rechts = false;
    bool alarm = false;
    bool knipperstatus = false;
    bool communicatie_actief = false;

    uint32_t laatste_knipper = 0;
    uint32_t laatste_ontvangst = 0;

    // =================================================
    // 6. HOOFDLUS
    // =================================================

    while (true)
    {
        uint32_t nu =
            to_ms_since_boot(get_absolute_time());

        // Ontvangen gegevens veilig overnemen
        uint32_t irq = save_and_disable_interrupts();

        bool ontvangen = nieuw_bericht;
        uint8_t data = status_byte;
        uint8_t teller = alive_counter;

        nieuw_bericht = false;

        restore_interrupts(irq);

        // =============================================
        // 7. CAN-BERICHT VERWERKEN
        // =============================================

        if (ontvangen)
        {
            // Bit 0: links
            links = (data & 0x01) != 0;

            // Bit 1: rechts
            rechts = (data & 0x02) != 0;

            // Bit 2: alarmlichten
            alarm = (data & 0x04) != 0;

            laatste_ontvangst = nu;
            communicatie_actief = true;

            printf(
                "RX | ID: 0x%03lX | "
                "Links: %d | Rechts: %d | "
                "Alarm: %d | Teller: %u\n",
                (unsigned long)ONTVANG_ID,
                links,
                rechts,
                alarm,
                (unsigned)teller
            );
        }

        // =============================================
        // 8. COMMUNICATIEBEWAKING
        // =============================================

        if (communicatie_actief &&
            nu - laatste_ontvangst >= TIMEOUT_MS)
        {
            links = false;
            rechts = false;
            alarm = false;

            communicatie_actief = false;

            printf("WAARSCHUWING: CAN-communicatie verloren!\n");
        }

        // =============================================
        // 9. KNIPPERFREQUENTIE
        // =============================================

        if (nu - laatste_knipper >= KNIPPER_TIJD_MS)
        {
            knipperstatus = !knipperstatus;
            laatste_knipper = nu;
        }

        // =============================================
        // 10. LEDS AANSTUREN
        // =============================================

        gpio_put(
            LED_LINKS,
            (links || alarm) && knipperstatus
        );

        gpio_put(
            LED_RECHTS,
            (rechts || alarm) && knipperstatus
        );

        sleep_ms(10);
    }

    return 0;
}