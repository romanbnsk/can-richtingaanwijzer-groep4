/* Instellingen van DEZE node. Pas alleen hier aan. */

#ifndef NODE_CONFIG_H
#define NODE_CONFIG_H

// Groep 4 = CAN_GROEP 2
#define CAN_GROEP            2

// 0 = zender, 1 = ontvanger
#define NODE_ONTVANGER       0

// Kristalfrequentie CAN-module
#define MCP2515_KRISTAL_MHZ  8

// 1 = loopback-zelftest, 0 = normale CAN-communicatie
#define CAN_TEST_LOOPBACK    0

// Officiele afspraken van de klas
#include "can_matrix.h"

// Bit timing: 250 kbit/s
#define CAN_CNF1  CAN_CNF1_8MHZ
#define CAN_CNF2  CAN_CNF2_8MHZ
#define CAN_CNF3  CAN_CNF3_8MHZ

// Inhoud CAN-bericht, byte 0
#define RICHTING_BIT_LINKS   0x01
#define RICHTING_BIT_RECHTS  0x02
#define RICHTING_BIT_ALARM   0x04

#endif