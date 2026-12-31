# CAN-node Richtingaanwijzer / Alarmlichten

Raspberry Pi Pico 2 W + MCP2515-module (8 MHz kristal), C met de Pico SDK en CMake,
zoals in de lessen Embedded Systems (Brightspace: "Get the toolchain working" en "Visual Studio Code").

## Bestanden
- `src/mcp2515.c`, `src/mcp2515.h` - MCP2515-library, opzet en namen gelijk aan het lesvoorbeeld `pico/mcp2515_ex`
  (can_init, can_tx_extended_data_frame, callbacks via INT op GP21), met een paar verbeteringen
- `src/mcp2515_regs.h` - registers, bits en SPI-instructies uit de datasheet
- `src/main.c` - applicatie: knoppen, state machine, 0x120 elke 100 ms + bij wijziging, verklikker-LED's, foutbewaking
- `CMakeLists.txt` - build; board = `pico2_w`

## Openen in Visual Studio Code (aanbevolen)
1. Installeer de extensie **Raspberry Pi Pico** (plus C/C++ en GitLens).
2. Pico-zijbalk -> **Import Project** -> kies deze map -> SDK-versie kiezen -> Import.
3. Onderin: **Compile** (bouwt `build/can_alarmlichten.uf2`) en **Run** (flasht via picotool).

## Of via de terminal (Ubuntu-VM uit de les)
    export PICO_SDK_PATH=~/pico-sdk
    mkdir build && cd build
    cmake ..                     # thuis testen (loopback)
    cmake -DTEST_LOOPBACK=0 ..   # echte CAN-bus met andere nodes
    make

Flashen: BOOTSEL ingedrukt houden, USB erin, `can_alarmlichten.uf2` naar de RP2350-schijf slepen.
Uitvoer lezen: `minicom -b 115200 -D /dev/ttyACM0`

## Aansluitingen
| Functie | Pico-pin |
|---|---|
| MCP2515 SO (via 1k/2k deler) | GP16 (pin 21) |
| MCP2515 CS | GP17 (pin 22) |
| MCP2515 SCK | GP18 (pin 24) |
| MCP2515 SI | GP19 (pin 25) |
| MCP2515 INT (via 1k/2k deler) | GP21 (pin 27) |
| MCP2515 VCC / GND | 5 V / GND (GND gemeenschappelijk met de Pico!) |
| Knop links / rechts / alarm (naar GND) | GP10 / GP11 / GP12 (pin 14/15/16) |
| LED links / rechts (330 ohm) | GP14 / GP15 (pin 19/20) |

## Bus
250 kbit/s (8 MHz kristal), 29-bit extended identifiers, SPI mode 1,1 op 100 kHz - gelijk aan het lesvoorbeeld.

## Berichten
- 0x120 RICHTING_STATUS (zendt, extended id): byte0 bit0 links, bit1 rechts, bit2 alarm; byte1 alive-teller
- 0x121 ACHTERLICHT_STATUS (ontvangt, optioneel): byte0 lampstand, byte1 lampuitval
