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
// Stuurt de lichtstand op 0x111 en luistert naar Ian op 0x211.
#define NAAM "Roman_zender"
#define ZENDER 1
#define TERUGMELDING 0
