# Generated Cmake Pico project file (aangepast voor de CAN-node, groep 4)

cmake_minimum_required(VERSION 3.13)

set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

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
set(PICO_BOARD pico2_w CACHE STRING "Board type")

# Pull in Raspberry Pi Pico SDK (must be before project)
include(pico_sdk_import.cmake)

project(can_node C CXX ASM)

pico_sdk_init()

add_executable(can_node
        main.c
        mcp2515.c
        timer.c
        knop.c
        richting.c
        )

# Strenge controle op onze eigen code (zoals in Les 3)
target_compile_options(can_node PRIVATE -Wall -Werror)

pico_set_program_name(can_node "can_node")
pico_set_program_version(can_node "0.1")

pico_enable_stdio_uart(can_node 0)
pico_enable_stdio_usb(can_node 1)

target_include_directories(can_node PRIVATE
        ${CMAKE_CURRENT_LIST_DIR}
        )

target_link_libraries(can_node
        pico_stdlib
        hardware_gpio
        hardware_spi
        pico_cyw43_arch_none
        )

pico_add_extra_outputs(can_node)