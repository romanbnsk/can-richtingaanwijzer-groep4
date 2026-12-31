/*
 * Project  : CAN-bus richtingaanwijzer en alarmlichten
 * Groep    : 4
 * Auteurs  : Roman Boulba en Ian den Biggelaar
 * Versie   : 5.6
 * Bestand  : node_config.h
 * Functie  : Rol van deze Pico.
 */
#pragma once
#include "protocol.h"
// Alleen deze ontvanger stuurt de lampstatus terug op 0x211.
#define NAAM "Ian_ontvanger"
#define ZENDER 0
#define TERUGMELDING 1
