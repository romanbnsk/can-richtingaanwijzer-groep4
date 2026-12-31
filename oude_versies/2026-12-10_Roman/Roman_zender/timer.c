#include "timer.h"
#include "pico/stdlib.h"

// Microseconden sinds boot gedeeld door 1000 = milliseconden
uint32_t get_time_ms(void) {
    return (uint32_t)(time_us_64() / 1000);
}