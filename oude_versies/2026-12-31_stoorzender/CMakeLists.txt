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

set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# Raspberry Pi Pico 2 W (RP2350)
set(PICO_BOARD pico2_w CACHE STRING "Board type")

include(pico_sdk_import.cmake)

project(can_stoorzender C CXX ASM)
set(CMAKE_C_STANDARD 11)

pico_sdk_init()

add_compile_options(-Wall -Werror)

add_executable(can_stoorzender
    src/main.c
    src/mcp2515.c
)

target_link_libraries(can_stoorzender
    pico_stdlib
    hardware_gpio
    hardware_spi
)

pico_enable_stdio_usb(can_stoorzender 1)
pico_enable_stdio_uart(can_stoorzender 0)

pico_add_extra_outputs(can_stoorzender)
