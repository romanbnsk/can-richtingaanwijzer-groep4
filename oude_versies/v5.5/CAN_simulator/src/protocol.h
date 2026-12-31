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

// Alleen een geldig bericht met een nieuwe tellerstand zet de timer terug.
static inline bool verwerk(Bewaking *b, const CAN_DATA_FRAME_STRUCT *f,
                           uint32_t nu, bool terug) {
    uint32_t id = terug ? CAN_ID_RICHTING_ALARM_TERUG : CAN_ID_RICHTING_ALARM;
    unsigned lengte = terug ? 3 : CAN_DLC_RICHTING_ALARM;
    if (f->id != id || f->datalen != lengte) return false;
    uint8_t s = f->data[0], t = f->data[lengte-1];
    if (terug) {
        // Ian stuurt uit, links, rechts, alarm of alarm met lokale storing.
        if (s != 0 && s != 0x04 && s != 0x08 && s != 0x1C && s != 0x3C) return false;
        if (f->data[1] != 0) return false; // gereserveerd voor lampdiagnose
    } else {
        // Ook als bit 3 een storing meldt, blijft de lichtstand geldig.
        const uint8_t bekend = RICHTING_BIT_LINKS | RICHTING_BIT_RECHTS |
                               RICHTING_BIT_ALARM | COMM_STORING;
        if ((s & ~bekend) || ((s & RICHTING_BIT_LINKS) && (s & RICHTING_BIT_RECHTS)))
            return false;
    }
    if (b->gezien && !can_alive_ok(t,b->teller)) return false;
    *b = (Bewaking){nu,s,t,true};
    return true;
}

static inline bool storing(Bewaking b, uint32_t nu, bool zender) {
    // Na drie gemiste cycli is er storing. De zender reageert ook direct op Ians storingsbit.
    return (nu-b.tijd >= CAN_TIMEOUT_FACTOR *
        (zender ? TERUG_MS : CAN_CYCLUS_RICHTING_ALARM_MS))
        || (zender && b.gezien && (b.status & VEILIG));
}

static inline uint8_t lampstatus(uint8_t stand, bool fout) {
    // De terugmelding beschrijft de gekozen lampen, ook tijdens de uitfase.
    if (fout) return VEILIG | 0x1Cu;
    if (stand & RICHTING_BIT_ALARM) return 0x1Cu;
    return (stand & 3u) << 2;
}

static inline bool lichtfase(uint32_t tijd, bool fout) {
    uint32_t t = tijd % (2u*HALF_MS);
    // Bij storing flitsen beide lampen twee keer. De lange pauze blijft 333 ms.
    if (!fout) return t < HALF_MS;
    uint32_t deel = HALF_MS / 3u;
    return (t < deel) || (t >= 2u * deel && t < HALF_MS);
}
