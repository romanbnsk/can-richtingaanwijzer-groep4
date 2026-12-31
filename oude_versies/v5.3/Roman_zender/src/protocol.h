#pragma once
#include <stdint.h>
#include <stdbool.h>
#define CAN_GROEP 2
#include "can_matrix.h"
#include "mcp2515.h"

// Groep 4. Bit 3 is ons voorstel voor de dashboardgroep.
#define RICHTING_BIT_LINKS  0x01u
#define RICHTING_BIT_RECHTS 0x02u
#define RICHTING_BIT_ALARM  0x04u
#define COMM_STORING        0x08u
#define VEILIG              0x20u
#define TERUG_MS            1000u
#define HALF_MS             333u

typedef struct {
    uint32_t tijd;
    uint8_t status, teller;
    bool gezien;
} Bewaking;

// Begin de opstarttermijn zodra de controller gereed is.
static inline bool verwerk(Bewaking *b, const CAN_DATA_FRAME_STRUCT *f,
                           uint32_t nu, bool terug) {
    uint32_t id = terug ? CAN_ID_RICHTING_ALARM_TERUG : CAN_ID_RICHTING_ALARM;
    unsigned lengte = terug ? 3 : CAN_DLC_RICHTING_ALARM;
    if (f->id != id || f->datalen != lengte) return false;
    uint8_t s = f->data[0], t = f->data[lengte-1];
    if (terug ? (s & 0xC3u) != 0 : ((s & 0xF0u) || (s & 3u)==3u)) return false;
    if (b->gezien && !can_alive_ok(t,b->teller)) return false;
    *b = (Bewaking){nu,s,t,true};
    return true;
}

static inline bool storing(Bewaking b, uint32_t nu, bool zender) {
    // De zender ziet ook een expliciete melding van de primaire ontvanger.
    return (nu-b.tijd >= CAN_TIMEOUT_FACTOR *
        (zender ? TERUG_MS : CAN_CYCLUS_RICHTING_ALARM_MS))
        || (zender && b.gezien && (b.status & VEILIG));
}

static inline uint8_t lampstatus(uint8_t stand, bool fout) {
    if (fout) return VEILIG | 0x1Cu;
    if (stand & RICHTING_BIT_ALARM) return 0x1Cu;
    return (stand & 3u) << 2;
}

static inline bool lichtfase(uint32_t tijd, bool fout) {
    uint32_t t = tijd % (2u*HALF_MS);
    // De lange uitfase blijft 333 ms. Alleen de aanfase wordt gesplitst.
    return t < HALF_MS && (!fout || t < 111u || t >= 222u);
}
