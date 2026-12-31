/* Instellingen van DEZE node. Pas alleen hier aan. */
#ifndef NODE_CONFIG_H
#define NODE_CONFIG_H

// Node 2 (richtingaanwijzer/alarm): groep 3 = CAN_GROEP 1, wij (groep 4) = CAN_GROEP 2 -> 0x111
#define CAN_GROEP            2
#define MCP2515_KRISTAL_MHZ  8    // kristal van onze module

// 1 = loopback-zelftest (geen tweede node nodig), 0 = normaal op de bus
#define CAN_TEST_LOOPBACK    0

// Officiele afspraken van de klas (niet zelf aanpassen)
#include "can_matrix.h"

// Bit timing voor onze driver (250 kbit/s, 87,5 %, uit can_matrix v1.0)
#define CAN_CNF1  CAN_CNF1_8MHZ
#define CAN_CNF2  CAN_CNF2_8MHZ
#define CAN_CNF3  CAN_CNF3_8MHZ

// Inhoud van ons bericht, byte 0 (bepaalt de zendende groep zelf)
#define RICHTING_BIT_LINKS   0x01
#define RICHTING_BIT_RECHTS  0x02
#define RICHTING_BIT_ALARM   0x04

#endif