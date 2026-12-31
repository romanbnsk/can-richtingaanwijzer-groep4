cmake_minimum_required(VERSION 3.13)

# Raspberry Pi Pico 2 W (RP2350). Pico 2 zonder W: "pico2", gewone Pico: "pico".
set(PICO_BOARD pico2_w CACHE STRING "Board type")

include(pico_sdk_import.cmake)

project(can_alarmlichten C CXX ASM)
set(CMAKE_C_STANDARD 11)

pico_sdk_init()

add_executable(can_alarmlichten
    src/main.c
    src/mcp2515.c
)

target_link_libraries(can_alarmlichten
    pico_stdlib
    hardware_spi
)

# printf via USB (seriele monitor op 115200), niet via UART
pico_enable_stdio_usb(can_alarmlichten 1)
pico_enable_stdio_uart(can_alarmlichten 0)

# 1 = loopback (thuis testen zonder andere nodes), 0 = echte CAN-bus
set(TEST_LOOPBACK 0 CACHE STRING "1 = loopback, 0 = echte bus")
target_compile_definitions(can_alarmlichten PRIVATE TEST_LOOPBACK=${TEST_LOOPBACK})

pico_add_extra_outputs(can_alarmlichten)
