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

# Raspberry Pi Pico VS Code Extension
if(WIN32)
    set(USERHOME $ENV{USERPROFILE})
else()
    set(USERHOME $ENV{HOME})
endif()

set(sdkVersion 2.3.1)
set(toolchainVersion 15_2_Rel1)
set(picotoolVersion 2.3.1)

set(picoVscode ${USERHOME}/.pico-sdk/cmake/pico-vscode.cmake)

if(EXISTS ${picoVscode})
    include(${picoVscode})
endif()

# Board selecteren
set(PICO_BOARD pico2_w CACHE STRING "Board type")

# Pico SDK importeren
include(pico_sdk_import.cmake)

# Projectnaam
project(can_ontvanger C CXX ASM)

# Pico SDK initialiseren
pico_sdk_init()

# Bronbestanden
add_executable(can_ontvanger
    main.c
    mcp2515.c
)

# Projectgegevens
pico_set_program_name(can_ontvanger "can_ontvanger")
pico_set_program_version(can_ontvanger "1.0")

# Seriële communicatie
pico_enable_stdio_uart(can_ontvanger 0)
pico_enable_stdio_usb(can_ontvanger 1)

# Benodigde bibliotheken
target_link_libraries(can_ontvanger
    pico_stdlib
    hardware_spi
    hardware_gpio
    hardware_sync
)

# Include-bestanden
target_include_directories(can_ontvanger PRIVATE
    ${CMAKE_CURRENT_LIST_DIR}
)

# UF2-bestand genereren
pico_add_extra_outputs(can_ontvanger)