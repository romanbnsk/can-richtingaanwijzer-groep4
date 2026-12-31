/*
 * Project  : CAN-bus richtingaanwijzer en alarmlichten
 * Groep    : 4
 * Auteurs  : Roman Boulba en Ian den Biggelaar
 * Versie   : 5.6
 * Bestand  : protocol.h
 * Functie  : Inhoud van de berichten 0x111 en 0x211, bewaking en knipperpatroon.
 */
#pragma once
#define VERSIE "5.6"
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

// Terugmelding op 0x211, byte 0: welke lampen de ontvanger aanstuurt.
#define LAMP_LINKS          0x04u
#define LAMP_RECHTS         0x08u
#define LAMP_ALARM          0x10u
#define LAMP_STORING        0x20u   // ontvanger hoort de zender niet meer
#define LAMPEN_ALARM        (LAMP_LINKS | LAMP_RECHTS | LAMP_ALARM)
#define TERUG_LENGTE        3u
#define TERUG_MS            1000u

#define HALF_MS             333u    // 333 ms aan en 333 ms uit is 1,5 Hz

// Aansluitingen die op elke Pico gelijk zijn.
#define LED_LINKS_PIN       14      // pin 19
#define LED_RECHTS_PIN      15      // pin 20
#define MCP_INT_PIN         21      // pin 27

typedef struct {
    uint32_t tijd;
    uint8_t status, teller;
    bool gezien;
} Bewaking;

// Alleen een geldig bericht met een nieuwe tellerstand zet de timer terug.
static inline bool verwerk(Bewaking *b, const CAN_DATA_FRAME_STRUCT *f,
                           uint32_t nu, bool terug) {
    uint32_t id = terug ? CAN_ID_RICHTING_ALARM_TERUG : CAN_ID_RICHTING_ALARM;
    unsigned lengte = terug ? TERUG_LENGTE : CAN_DLC_RICHTING_ALARM;
    if (f->id != id || f->datalen != lengte) return false;
    uint8_t s = f->data[0], t = f->data[lengte-1];
    if (terug) {
        // Geldig zijn uit, links, rechts, alarm of storing.
        if (s != 0 && s != LAMP_LINKS && s != LAMP_RECHTS &&
            s != LAMPEN_ALARM && s != (LAMP_STORING | LAMPEN_ALARM)) return false;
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
    // Na drie gemiste cycli is er storing. De zender reageert ook direct op het storingsbit in de terugmelding.
    return (nu-b.tijd >= CAN_TIMEOUT_FACTOR *
        (zender ? TERUG_MS : CAN_CYCLUS_RICHTING_ALARM_MS))
        || (zender && b.gezien && (b.status & LAMP_STORING));
}

static inline uint8_t lampstatus(uint8_t stand, bool fout) {
    // De terugmelding beschrijft de gekozen lampen, ook tijdens de uitfase.
    if (fout) return LAMP_STORING | LAMPEN_ALARM;
    if (stand & RICHTING_BIT_ALARM) return LAMPEN_ALARM;
    if (stand & RICHTING_BIT_LINKS) return LAMP_LINKS;
    if (stand & RICHTING_BIT_RECHTS) return LAMP_RECHTS;
    return 0;
}

static inline bool lichtfase(uint32_t tijd, bool fout) {
    uint32_t t = tijd % (2u*HALF_MS);
    // Bij storing flitsen beide lampen twee keer. De lange pauze blijft 333 ms.
    if (!fout) return t < HALF_MS;
    uint32_t deel = HALF_MS / 3u;
    return (t < deel) || (t >= 2u * deel && t < HALF_MS);
}
