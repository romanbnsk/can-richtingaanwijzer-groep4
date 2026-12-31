#ifndef CAN_MATRIX_H
#define CAN_MATRIX_H

#include <stdint.h>
#include <stdbool.h>

// Matrixversie
#define CAN_MATRIX_VERSIE "2.0"

// =====================================================
// 1. GROEPSINSTELLINGEN
// =====================================================

#ifndef CAN_GROEP
#error "Zet CAN_GROEP op 1 of 2 in main.c"
#endif

#if (CAN_GROEP != 1) && (CAN_GROEP != 2)
#error "CAN_GROEP moet 1 of 2 zijn"
#endif

#define CAN_ID_EIGEN(basis)      ((basis) + (CAN_GROEP - 1))
#define CAN_ID_GROEP_VAN(id)     (((id) & 0x01) + 1)

#define CAN_OFFSET_TERUG         0x100

// =====================================================
// 2. CAN-FILTERS
// =====================================================

#define CAN_MASK_EXACT           0x1FFFFFFF
#define CAN_MASK_GPS             0x1FFFFFFD
#define CAN_MASK_BEIDE_GROEPEN   0x7FE

// =====================================================
// 3. CAN-BITRATE
// =====================================================

#define CAN_BITRATE              250000

#define CAN_CNF1_8MHZ            0x00
#define CAN_CNF2_8MHZ            0xBC
#define CAN_CNF3_8MHZ            0x01

#define CAN_CNF1_16MHZ           0x01
#define CAN_CNF2_16MHZ           0xBC
#define CAN_CNF3_16MHZ           0x01

// =====================================================
// 4. ALGEMENE INSTELLINGEN
// =====================================================

#define CAN_NIET_BESCHIKBAAR_U8  0xFF
#define CAN_FOUT_U8              0xFE

#define CAN_NIET_BESCHIKBAAR_U16 0xFFFF
#define CAN_FOUT_U16             0xFFFE

#define CAN_NIET_BESCHIKBAAR_I32 0x7FFFFFFF

#define CAN_TIMEOUT_FACTOR       3
#define CAN_MIN_TUSSENTIJD_MS    20

#define CAN_ID_TEST_MIN          0x700

// =====================================================
// 5. CLAXONKNOP
// =====================================================

#define CAN_ID_CLAXON_KNOP_BASIS     0x100

#define CAN_ID_CLAXON_KNOP \
    CAN_ID_EIGEN(CAN_ID_CLAXON_KNOP_BASIS)

#define CAN_ID_CLAXON_KNOP_TERUG \
    CAN_ID_EIGEN(CAN_ID_CLAXON_KNOP_BASIS + CAN_OFFSET_TERUG)

#define CAN_DLC_CLAXON_KNOP          2
#define CAN_CYCLUS_CLAXON_KNOP_MS    100

// =====================================================
// 6. RICHTINGAANWIJZERS EN ALARMLICHTEN
// =====================================================
//
// CAN_GROEP 1: zend-ID 0x110
// CAN_GROEP 2: zend-ID 0x111
//
// CAN_GROEP 1: terugmeld-ID 0x210
// CAN_GROEP 2: terugmeld-ID 0x211
//
// Byte 0:
// Bit 0 = richting links
// Bit 1 = richting rechts
// Bit 2 = alarmlichten
//
// Byte 1:
// Alive counter
//
// =====================================================

#define CAN_ID_RICHTING_ALARM_BASIS  0x110

#define CAN_ID_RICHTING_ALARM \
    CAN_ID_EIGEN(CAN_ID_RICHTING_ALARM_BASIS)

#define CAN_ID_RICHTING_ALARM_TERUG \
    CAN_ID_EIGEN(CAN_ID_RICHTING_ALARM_BASIS + CAN_OFFSET_TERUG)

#define CAN_DLC_RICHTING_ALARM       2
#define CAN_CYCLUS_RICHTING_ALARM_MS 500

// =====================================================
// 7. ACHTERLICHT
// =====================================================

#define CAN_ID_ACHTERLICHT_BASIS     0x120

#define CAN_ID_ACHTERLICHT \
    CAN_ID_EIGEN(CAN_ID_ACHTERLICHT_BASIS)

#define CAN_ID_ACHTERLICHT_TERUG \
    CAN_ID_EIGEN(CAN_ID_ACHTERLICHT_BASIS + CAN_OFFSET_TERUG)

#define CAN_DLC_ACHTERLICHT          3
#define CAN_CYCLUS_ACHTERLICHT_MS    1000

// =====================================================
// 8. AUTOPILOT
// =====================================================

#define CAN_ID_AUTOPILOT_BASIS       0x130

#define CAN_ID_AUTOPILOT \
    CAN_ID_EIGEN(CAN_ID_AUTOPILOT_BASIS)

#define CAN_ID_AUTOPILOT_TERUG \
    CAN_ID_EIGEN(CAN_ID_AUTOPILOT_BASIS + CAN_OFFSET_TERUG)

#define CAN_DLC_AUTOPILOT            3
#define CAN_CYCLUS_AUTOPILOT_MS      200

// =====================================================
// 9. VERSNELLINGSBAK
// =====================================================

#define CAN_ID_VERSNELLINGSBAK_BASIS 0x140

#define CAN_ID_VERSNELLINGSBAK \
    CAN_ID_EIGEN(CAN_ID_VERSNELLINGSBAK_BASIS)

#define CAN_ID_VERSNELLINGSBAK_TERUG \
    CAN_ID_EIGEN(CAN_ID_VERSNELLINGSBAK_BASIS + CAN_OFFSET_TERUG)

#define CAN_DLC_VERSNELLINGSBAK       4
#define CAN_CYCLUS_VERSNELLINGSBAK_MS 100

// =====================================================
// 10. ENGINE POWER
// =====================================================

#define CAN_ID_ENGINE_POWER_BASIS    0x150

#define CAN_ID_ENGINE_POWER \
    CAN_ID_EIGEN(CAN_ID_ENGINE_POWER_BASIS)

#define CAN_ID_ENGINE_POWER_TERUG \
    CAN_ID_EIGEN(CAN_ID_ENGINE_POWER_BASIS + CAN_OFFSET_TERUG)

#define CAN_DLC_ENGINE_POWER         7
#define CAN_CYCLUS_ENGINE_POWER_MS   100

// =====================================================
// 11. ENGINE STATUS
// =====================================================

#define CAN_ID_ENGINE_STATUS_BASIS   0x160

#define CAN_ID_ENGINE_STATUS \
    CAN_ID_EIGEN(CAN_ID_ENGINE_STATUS_BASIS)

#define CAN_ID_ENGINE_STATUS_TERUG \
    CAN_ID_EIGEN(CAN_ID_ENGINE_STATUS_BASIS + CAN_OFFSET_TERUG)

#define CAN_DLC_ENGINE_STATUS        5
#define CAN_CYCLUS_ENGINE_STATUS_MS  1000

// =====================================================
// 12. GPS
// =====================================================

#define CAN_ID_GPS_POSITIE_BASIS      0x170

#define CAN_ID_GPS_POSITIE \
    CAN_ID_EIGEN(CAN_ID_GPS_POSITIE_BASIS)

#define CAN_ID_GPS_POSITIE_TERUG \
    CAN_ID_EIGEN(CAN_ID_GPS_POSITIE_BASIS + CAN_OFFSET_TERUG)

#define CAN_DLC_GPS_POSITIE          8
#define CAN_CYCLUS_GPS_MS            200

#define CAN_ID_GPS_STATUS_BASIS       0x172

#define CAN_ID_GPS_STATUS \
    CAN_ID_EIGEN(CAN_ID_GPS_STATUS_BASIS)

#define CAN_DLC_GPS_STATUS           7

// =====================================================
// 13. DASHBOARD
// =====================================================

#define CAN_ID_DASHBOARD_BASIS        0x180

#define CAN_ID_DASHBOARD \
    CAN_ID_EIGEN(CAN_ID_DASHBOARD_BASIS)

#define CAN_ID_DASHBOARD_TERUG \
    CAN_ID_EIGEN(CAN_ID_DASHBOARD_BASIS + CAN_OFFSET_TERUG)

#define CAN_DLC_DASHBOARD            2
#define CAN_CYCLUS_DASHBOARD_MS      1000

// =====================================================
// 14. CLAXON
// =====================================================

#define CAN_ID_CLAXON_BASIS           0x190

#define CAN_ID_CLAXON \
    CAN_ID_EIGEN(CAN_ID_CLAXON_BASIS)

#define CAN_ID_CLAXON_TERUG \
    CAN_ID_EIGEN(CAN_ID_CLAXON_BASIS + CAN_OFFSET_TERUG)

#define CAN_DLC_CLAXON               2
#define CAN_CYCLUS_CLAXON_MS         1000

// =====================================================
// 15. HULPFUNCTIES
// =====================================================

// Unsigned 16-bit waarde opslaan
static inline void can_put_u16(
    uint8_t *data,
    uint8_t pos,
    uint16_t waarde)
{
    data[pos] = (uint8_t)(waarde & 0xFF);
    data[pos + 1] = (uint8_t)(waarde >> 8);
}

// Unsigned 16-bit waarde uitlezen
static inline uint16_t can_get_u16(
    const uint8_t *data,
    uint8_t pos)
{
    return (uint16_t)(
        data[pos] |
        (data[pos + 1] << 8)
    );
}

// Signed 16-bit waarde opslaan
static inline void can_put_i16(
    uint8_t *data,
    uint8_t pos,
    int16_t waarde)
{
    can_put_u16(data, pos, (uint16_t)waarde);
}

// Signed 16-bit waarde uitlezen
static inline int16_t can_get_i16(
    const uint8_t *data,
    uint8_t pos)
{
    return (int16_t)can_get_u16(data, pos);
}

// Signed 32-bit waarde opslaan
static inline void can_put_i32(
    uint8_t *data,
    uint8_t pos,
    int32_t waarde)
{
    uint32_t u = (uint32_t)waarde;

    data[pos]     = (uint8_t)(u & 0xFF);
    data[pos + 1] = (uint8_t)((u >> 8) & 0xFF);
    data[pos + 2] = (uint8_t)((u >> 16) & 0xFF);
    data[pos + 3] = (uint8_t)(u >> 24);
}

// Signed 32-bit waarde uitlezen
static inline int32_t can_get_i32(
    const uint8_t *data,
    uint8_t pos)
{
    uint32_t u =
          (uint32_t)data[pos]
        | ((uint32_t)data[pos + 1] << 8)
        | ((uint32_t)data[pos + 2] << 16)
        | ((uint32_t)data[pos + 3] << 24);

    return (int32_t)u;
}

// Communicatietimeout controleren
static inline bool can_timeout(
    uint32_t nu_ms,
    uint32_t laatst_ms,
    uint32_t cyclus_ms)
{
    int32_t verschil_ms =
        (int32_t)(nu_ms - laatst_ms);

    return verschil_ms >=
        (int32_t)(CAN_TIMEOUT_FACTOR * cyclus_ms);
}

// Alive counter controleren
static inline bool can_alive_ok(
    uint8_t nieuw,
    uint8_t vorig)
{
    return nieuw != vorig;
}

#endif