#include "richting.h"
#include "knop.h"
#include "pico/stdlib.h"
#include "node_config.h"

// ---------- Pinnen ----------
#define LED_LINKS     14   // pin 19
#define LED_RECHTS    15   // pin 20
#define KNOP_LINKS    10   // pin 14
#define KNOP_RECHTS   11   // pin 15
#define KNOP_ALARM    12   // pin 16

#define KNIPPER_MS    HALF_MS  // ~1,5 Hz

// ---------- Interne toestand ----------
static knop_t knop_links, knop_rechts, knop_alarm;
static richting_t richting = RICHTING_UIT;
static bool alarm = false;

static bool knipper_fase = false;
static uint32_t vorige_knipper_ms = 0;

static void led_uitgang_init(unsigned int pin) {
    gpio_init(pin);
    gpio_set_dir(pin, GPIO_OUT);
    gpio_put(pin, 0);
}

void richting_init(void) {
    led_uitgang_init(LED_LINKS);
    led_uitgang_init(LED_RECHTS);
    knop_init(&knop_links,  KNOP_LINKS);
    knop_init(&knop_rechts, KNOP_RECHTS);
    knop_init(&knop_alarm,  KNOP_ALARM);
}

bool richting_update(uint32_t nu_ms) {
    // Tijdens alarm mag een druk op links of rechts het ritme niet verstoren.
    uint8_t oud = lampstatus(richting_can_byte(), false);
    bool gewijzigd = false;

    if (knop_ingedrukt(&knop_links, nu_ms)) {
        richting = (richting == RICHTING_LINKS) ? RICHTING_UIT : RICHTING_LINKS;
        gewijzigd = true;
    }
    if (knop_ingedrukt(&knop_rechts, nu_ms)) {
        richting = (richting == RICHTING_RECHTS) ? RICHTING_UIT : RICHTING_RECHTS;
        gewijzigd = true;
    }
    if (knop_ingedrukt(&knop_alarm, nu_ms)) {
        alarm = !alarm;
        gewijzigd = true;
    }

    if (lampstatus(richting_can_byte(), false) != oud) {
        // Direct met 'aan' beginnen zodat de LED meteen reageert
        knipper_fase = true;
        vorige_knipper_ms = nu_ms;
    }
    return gewijzigd;
}

void richting_leds_update(uint32_t nu_ms) {
    if ((nu_ms - vorige_knipper_ms) >= KNIPPER_MS) {
        // Haal gemiste stappen in zonder het ritme te verschuiven.
        uint32_t stappen = (nu_ms - vorige_knipper_ms) / KNIPPER_MS;
        vorige_knipper_ms += stappen * KNIPPER_MS;
        if (stappen % 2) knipper_fase = !knipper_fase;
    }

    bool links_aan = false;
    bool rechts_aan = false;

    if (alarm) {                         // alarm gaat voor richting
        links_aan = rechts_aan = knipper_fase;
    } else if (richting == RICHTING_LINKS) {
        links_aan = knipper_fase;
    } else if (richting == RICHTING_RECHTS) {
        rechts_aan = knipper_fase;
    }

    gpio_put(LED_LINKS, links_aan);
    gpio_put(LED_RECHTS, rechts_aan);
}

uint8_t richting_can_byte(void) {
    // We sturen de gekozen stand door. Elke Pico regelt zelf het knipperen.
    uint8_t b = 0;
    if (richting == RICHTING_LINKS)  b |= RICHTING_BIT_LINKS;
    if (richting == RICHTING_RECHTS) b |= RICHTING_BIT_RECHTS;
    if (alarm)                       b |= RICHTING_BIT_ALARM;
    return b;
}

richting_t richting_huidig(void) { return richting; }
bool richting_alarm(void)        { return alarm; }

const char *richting_naam(richting_t r) {
    switch (r) {
        case RICHTING_LINKS:  return "LINKS";
        case RICHTING_RECHTS: return "RECHTS";
        default:              return "UIT";
    }
}