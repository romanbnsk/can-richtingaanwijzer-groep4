# CAN-bus richtingaanwijzer en alarmlichten, v5.6

CAN-node voor de richtingaanwijzer en alarmlichten van een tractor, op Raspberry Pi Pico 2 W
met MCP2515. Gemaakt in het CAN-miniproject van Avans Hogeschool, Breda.

Auteurs: Roman Boulba en Ian den Biggelaar (groep 4).

## Overzicht van het project (groep 4)

| Map | Rol | Zendt | Ontvangt |
|---|---|---|---|
| Roman_zender | knoppen lezen, lichtstand versturen | 0x111, elke 500 ms en bij een wijziging | 0x211 |
| Ian_ontvanger | lampen aansturen en terugmelden | 0x211, elke 1000 ms en bij een wijziging | 0x111 |
| Roman_ontvanger | lampen aansturen, luistert alleen | - | 0x111 |
| CAN_simulator | bootst de andere groepen na | 40 overige berichten | 0x111 |

**Let op:** gebruik de simulator alleen op de eigen testbus, nooit op de bus van de klas.

De eerste drie gebruiken dezelfde `main.c`. In `node_config.h` staat de rol.

## Bouwen en flashen

1. Open de projectmap in VS Code met de Raspberry Pi Pico-extensie.
2. Kies *Compile Project*. Het `.uf2`-bestand komt in de map `build`.
3. Houd BOOTSEL ingedrukt, sluit de Pico 2 W aan en kopieer het `.uf2`-bestand.
4. Open de seriele monitor. Elke node meldt daar zijn versie.

Module: MCP2515 met 8 MHz-kristal, 250 kbit/s. Zet aan beide uiteinden van de bus 120 ohm.

## Gedrag bij storing

- Geen geldig bericht 0x111 gedurende 1500 ms, of een stilstaande teller: beide lampen
  flitsen dubbel (111 ms aan, 111 ms uit, 111 ms aan, 333 ms uit).
- Geen terugmelding 0x211 gedurende 3000 ms, of de ontvanger meldt storing: de zender
  zet bit 3 (0x08) in byte 0 van 0x111. Dit is ons voorstel voor de dashboardgroep.
- MCP2515 reageert niet: drie pogingen bij het opstarten, daarna elke seconde opnieuw.
  De node gaat vanzelf verder als de verbinding terug is.

## Versies

De data tot en met v5.2 komen uit de koppen van de oudere bronbestanden van de ontvanger.
Eerdere versies staan in `oude_versies`.

| Versie | Datum | Wijziging |
|---|---|---|
| 1.0 | 12-11-2026 | Eerste versie |
| 2.0 | 19-11-2026 | Callbacks, opzet volgens het lesvoorbeeld |
| 3.0 | 26-11-2026 | Klasafspraken over ID en cyclustijd |
| 3.1 | 26-11-2026 | Hoofdlus opgesplitst in functies |
| 4.0 | 03-12-2026 | can_matrix.h 1.0, 29-bits ID |
| 5.0 | 10-12-2026 | can_matrix.h 2.0, klasdriver met hardwarefilter |
| 5.2 | 10-12-2026 | Vangnet: berichten ook ophalen na een gemiste interrupt |
| 5.3 | 31-12-2026 | Samengevoegd: gedeelde main.c en protocol.h, storingspatroon, terugmelding en dashboardbit |
| 5.4 | 31-12-2026 | Strengere controle van berichten, fouttellers in de log, herstel na bus-off |
| 5.5 | 31-12-2026 | Toelichting in de code verbeterd |
| 5.6 | 31-12-2026 | Herstel na SPI-storing, namen voor vaste getallen, ongebruikte functies weg, bestandskoppen |

## Herkomst van de code

- De MCP2515-driver is gebaseerd op het lesvoorbeeld van D. Kroeske
  (https://github.com/dkroeske/AVD-E-DIG-2023) in de versie van de klas.
- `can_matrix.h` bevat de klasafspraken van D. van der Zande
  (https://github.com/dannyvanderzande/Canbus-Basis), versie 2.0.
- Claude (Anthropic) is gebruikt bij het schrijven, controleren en samenvoegen van de code.
