# == DO NOT EDIT THE FOLLOWING LINES for the Raspberry Pi Pico VS Code Extension to work ==
if(WIN32)
    set(USERHOME $ENV{USERPROFILE})
else()
    set(USERHOME $ENV{HOME})
endif()
set(sdkVersion 2.3.1)
set(toolchainVersion 15_2_Rel1)
set(picotoolVersion 2.3.1)
set(picoVscode ${USERHOME}/.pico-sdk/cmake/pico-vscode.cmake)
if (EXISTS ${picoVscode})
    include(${picoVscode})
endif()
# ====================================================================================
cmake_minimum_required(VERSION 3.13)

set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# Board selecteren
set(PICO_BOARD pico2_w CACHE STRING "Board type")

# Pico SDK importeren
include(pico_sdk_import.cmake)

# Projectnaam
project(Roman_zender C CXX ASM)

# Pico SDK initialiseren
pico_sdk_init()

# Bronbestanden
add_executable(Roman_zender
    src/main.c
    src/richting.c
    src/knop.c
    src/mcp2515.c
)

# Projectgegevens
pico_set_program_name(Roman_zender "Roman_zender")
pico_set_program_version(Roman_zender "5.6")

# Seriële communicatie
pico_enable_stdio_uart(Roman_zender 0)
pico_enable_stdio_usb(Roman_zender 1)

# Benodigde bibliotheken
target_link_libraries(Roman_zender
    pico_stdlib
    hardware_spi
    hardware_gpio
    hardware_sync
)

# Include-bestanden
target_include_directories(Roman_zender PRIVATE
    ${CMAKE_CURRENT_LIST_DIR}/src
)

# UF2-bestand genereren
pico_add_extra_outputs(Roman_zender)
