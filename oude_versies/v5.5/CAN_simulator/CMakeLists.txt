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

project(CAN_simulator C CXX ASM)
set(CMAKE_C_STANDARD 11)

pico_sdk_init()

add_compile_options(-Wall -Werror)

add_executable(CAN_simulator
    src/main.c
    src/mcp2515.c
)

target_link_libraries(CAN_simulator
    pico_stdlib
    hardware_gpio
    hardware_spi
    hardware_sync
)

pico_enable_stdio_usb(CAN_simulator 1)
pico_enable_stdio_uart(CAN_simulator 0)

pico_set_program_name(CAN_simulator "CAN_simulator")
pico_set_program_version(CAN_simulator "5.4")
pico_add_extra_outputs(CAN_simulator)
