/* *************************************************
Basic MCP2515 CAN library. Rx and Tx of CAN frames
(driver uit Les 3, aangepast voor het tractornetwerk; zie "AANGEPAST")

Connections:
MCP2515         PICO            (pin)
---------------------------------------------------------
Vcc    <-->     Vbus            (#40)
GND    <-->     GND             (#38 or other ground pin)
CS     <-->     SPI0_CSn        (#22 / GP17)
SO     <-->     SPI0_RX         (#21 / GP16)
SI     <-->     SPI0_TX         (#25 / GP19)
SCK    <-->     SPI0_SCK        (#24 / GP18)
INT    <-->     GPIO_21         (#27 / GP21)

AANGEPAST t.o.v. Les 3:
 1. Bit timing uit can_matrix.h (250 kbit/s, samplepunt 87,5 %).
 2. Nieuwe functie can_tx_standard_data_frame() voor 11-bit ID's.
 3. Interrupt-afhandeling leest RX0 en RX1 allebei uit en wist
    foutvlaggen. Anders blijft INT laag hangen en komt er nooit
    meer een dalende flank (= geen ontvangst meer).
 4. can_service(): vangnet dat je vanuit main() aanroept.
***************************************************/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "pico/stdlib.h"
#include "pico/binary_info.h"
#include "hardware/gpio.h"
#include "hardware/spi.h"
#include "hardware/sync.h"
#include "mcp2515_regs.h"
#include "mcp2515.h"
#include "node_config.h"

#define CAN_INT_PIN 21

static inline void spi_cs_select(void);
static inline void spi_cs_deselect(void);
static void mcp2515_handle_interrupts(void);

// CAN function pointers (callbacks)
void (*can_rx_fp)(CAN_DATA_FRAME_STRUCT *) = NULL;
void (*can_tx_fp)(CAN_DATA_FRAME_STRUCT *) = NULL;
void (*can_err_fp)(CAN_ERR_FRAME_STRUCT *) = NULL;

void can_init(uint8_t mode) {
    // Init SPI0 op 100 kHz
    spi_init(spi0, 100000);
    spi_set_format(spi0, 8, SPI_CPOL_1, SPI_CPHA_1, SPI_MSB_FIRST);
    gpio_set_function(PICO_DEFAULT_SPI_RX_PIN, GPIO_FUNC_SPI);
    gpio_set_function(PICO_DEFAULT_SPI_SCK_PIN, GPIO_FUNC_SPI);
    gpio_set_function(PICO_DEFAULT_SPI_TX_PIN, GPIO_FUNC_SPI);

    bi_decl(bi_3pins_with_func(PICO_DEFAULT_SPI_RX_PIN, PICO_DEFAULT_SPI_TX_PIN, PICO_DEFAULT_SPI_SCK_PIN, GPIO_FUNC_SPI));

    gpio_init(PICO_DEFAULT_SPI_CSN_PIN);
    gpio_set_dir(PICO_DEFAULT_SPI_CSN_PIN, GPIO_OUT);
    gpio_put(PICO_DEFAULT_SPI_CSN_PIN, 1);

    bi_decl(bi_1pin_with_name(PICO_DEFAULT_SPI_CSN_PIN, "spi CS"));

    // Init MCP2515 registers (eerst, zodat er geen oude vlaggen meer staan)
    mcp2515_init(mode);

    // AANGEPAST: INT-pin expliciet als ingang met pull-up
    gpio_init(CAN_INT_PIN);
    gpio_set_dir(CAN_INT_PIN, GPIO_IN);
    gpio_pull_up(CAN_INT_PIN);

    // Interrupt handler voor MCP2515 INT-pin op GPIO 21
    gpio_set_irq_enabled_with_callback(CAN_INT_PIN, GPIO_IRQ_EDGE_FALL, true, &mcp2515_callback);
}

// Zoek een vrije zendbuffer (van de 3). Geeft 0xFF als alles vol is.
static uint8_t find_free_tx_buffer(void) {
    uint8_t status = mcp2515_read_status();
    if (!(status & 0x04)) return 0x00;
    if (!(status & 0x10)) return 0x01;
    if (!(status & 0x40)) return 0x02;
    return 0xFF;
}

uint8_t can_tx_extended_data_frame(CAN_DATA_FRAME_STRUCT *frame) {
    uint8_t tx_buf_id = find_free_tx_buffer();
    if (tx_buf_id == 0xFF) {
        printf("Error finding free transmitbuffer\n");
        return 1;
    }

    uint8_t buf[13];
    uint8_t datalen = frame->datalen <= 8 ? frame->datalen : 8;

    // Bouw buffer voor Extended ID (29-bit)
    buf[0] = (uint8_t) ((frame->id << 3) >> 24);                                        // TXBnSIDH
    buf[1] = (uint8_t) ((((frame->id << 3) | (frame->id & 0x00030000)) >> 16) | EXIDE); // TXBnSIDL
    buf[2] = (uint8_t) (frame->id >> 8);                                                // TXBnEID8
    buf[3] = (uint8_t) (frame->id);                                                     // TXBnEID0
    buf[4] = datalen;                                                                   // TXBnDLC

    memset(&buf[5], 0, 8);
    for (uint8_t idx = 0; idx < datalen; idx++) {
        buf[5 + idx] = frame->data[idx];
    }

    mcp2515_load_tx_buffer(tx_buf_id, buf, 13);
    mcp2515_RTS(tx_buf_id);
    return 0;
}

// AANGEPAST: standaard frame met 11-bit ID (afspraak 5 tractornetwerk)
uint8_t can_tx_standard_data_frame(CAN_DATA_FRAME_STRUCT *frame) {
    uint8_t tx_buf_id = find_free_tx_buffer();
    if (tx_buf_id == 0xFF) {
        printf("Error finding free transmitbuffer\n");
        return 1;
    }

    uint8_t buf[13];
    uint8_t datalen = frame->datalen <= 8 ? frame->datalen : 8;
    uint16_t id = (uint16_t)(frame->id & 0x7FF);

    buf[0] = (uint8_t) (id >> 3);           // TXBnSIDH: SID10..SID3
    buf[1] = (uint8_t) ((id & 0x07) << 5);  // TXBnSIDL: SID2..SID0, EXIDE = 0
    buf[2] = 0x00;                          // TXBnEID8 (niet gebruikt)
    buf[3] = 0x00;                          // TXBnEID0 (niet gebruikt)
    buf[4] = datalen;                       // TXBnDLC, RTR = 0 (dataframe)

    memset(&buf[5], 0, 8);
    for (uint8_t idx = 0; idx < datalen; idx++) {
        buf[5 + idx] = frame->data[idx];
    }

    mcp2515_load_tx_buffer(tx_buf_id, buf, 13);
    mcp2515_RTS(tx_buf_id);
    return 0;
}

void can_set_rx_handler( void (*f)(CAN_DATA_FRAME_STRUCT *) ) {
    if (f != NULL) can_rx_fp = f;
}

void can_set_tx_handler( void (*f)(CAN_DATA_FRAME_STRUCT *) ) {
    if (f != NULL) can_tx_fp = f;
}

void can_set_err_handler( void (*f)(CAN_ERR_FRAME_STRUCT *) ) {
    if (f != NULL) can_err_fp = f;
}

void mcp2515_init(uint8_t mode) {
    mcp2515_reset();
    sleep_ms(10);

    // Wis maskers zodat alle berichten worden doorgelaten
    mcp2515_write_register(RXM0SIDH, 0x00);
    mcp2515_write_register(RXM0SIDL, 0x00);
    mcp2515_write_register(RXM0EID8, 0x00);
    mcp2515_write_register(RXM0EID0, 0x00);
    mcp2515_write_register(RXM1SIDH, 0x00);
    mcp2515_write_register(RXM1SIDL, 0x00);
    mcp2515_write_register(RXM1EID8, 0x00);
    mcp2515_write_register(RXM1EID0, 0x00);

    // AANGEPAST: bit timing uit can_matrix.h (250 kbit/s, samplepunt 87,5 %)
    mcp2515_write_register(CNF1, CAN_CNF1);
    mcp2515_write_register(CNF2, CAN_CNF2);
    mcp2515_write_register(CNF3, CAN_CNF3);

    // MERRE uit: anders een interrupt bij elke mislukte poging (storm zonder ACK)
    mcp2515_write_register(CANINTE, ERRIE | RX1IE | RX0IE);

    // Zet modus (REQOP_NORMAL of REQOP_LOOPBACK)
    mcp2515_write_register(CANCTRL, mode);

    // Controleer of modus goed is ingesteld
    uint8_t dummy = mcp2515_read_register(CANSTAT);
    if (mode != (dummy & 0xE0)) {
        printf("Error setting mode! CANSTAT = 0x%02X\n", dummy);
        mcp2515_write_register(CANCTRL, mode);
    }
}

// Zet ruwe ontvangstbuffer om naar een frame en geef door aan main.c
static void process_rx_buffer(uint8_t buffer_id) {
    uint8_t buf[13];
    mcp2515_read_rx_buffer(buffer_id, buf, 13);   // wist ook RXnIF

    CAN_DATA_FRAME_STRUCT frame;
    if (buf[1] & 0x08) {
        // Extended ID (29-bit)
        uint8_t b3 = (buf[0] >> 3);
        uint8_t b2 = (buf[0] << 5) | ((buf[1] & 0xE0) >> 3) | (buf[1] & 0x03);
        uint8_t b1 = buf[2];
        uint8_t b0 = buf[3];
        frame.id = ((uint32_t)b3 << 24) | ((uint32_t)b2 << 16) | ((uint32_t)b1 << 8) | b0;
    } else {
        // Standard ID (11-bit)
        frame.id = ((uint32_t)buf[0] << 3) | (buf[1] >> 5);
    }

    frame.datalen = (buf[4] & 0x0F) <= 8 ? (buf[4] & 0x0F) : 8;
    for (uint8_t idx = 0; idx < frame.datalen; idx++) {
        frame.data[idx] = buf[5 + idx];
    }

    if (can_rx_fp != NULL) {
        can_rx_fp(&frame);
    }
}

// AANGEPAST: alle openstaande vlaggen afhandelen tot INT weer hoog is
static void mcp2515_handle_interrupts(void) {
    for (int ronde = 0; ronde < 4; ronde++) {
        uint8_t status = mcp2515_read_register(CANINTF);
        if ((status & (RX0IF | RX1IF | ERRIF | MERRF)) == 0) {
            break;
        }

        if (status & RX0IF) process_rx_buffer(0);
        if (status & RX1IF) process_rx_buffer(1);

        if (status & (ERRIF | MERRF)) {
            CAN_ERR_FRAME_STRUCT err;
            err.rTEC = mcp2515_read_register(TEC);
            err.rREC = mcp2515_read_register(REC);
            err.rEFLG = mcp2515_read_register(EFLG);
            err.rCANINTF = status;

            // Overloop-vlaggen (RX0OVR/RX1OVR) en interruptvlaggen wissen
            mcp2515_bit_modify(EFLG, 0xC0, 0x00);
            mcp2515_bit_modify(CANINTF, ERRIF | MERRF, 0x00);

            if (can_err_fp != NULL) {
                can_err_fp(&err);
            }
        }
    }
}

void mcp2515_callback(uint gpio, uint32_t events) {
    (void)events;
    if (gpio == CAN_INT_PIN) {
        mcp2515_handle_interrupts();
    }
}

// AANGEPAST: vangnet. Roep dit regelmatig aan in de while(true)-lus.
// Staat de INT-pin laag zonder dat de interrupt iets deed, dan halen
// we de berichten hier alsnog op.
void can_service(void) {
    if (!gpio_get(CAN_INT_PIN)) {
        uint32_t irq_status = save_and_disable_interrupts();
        mcp2515_handle_interrupts();
        restore_interrupts(irq_status);
    }
}

void mcp2515_reset(void) {
    uint8_t buf[] = { CAN_RESET };

    uint32_t irq_status = save_and_disable_interrupts();
    spi_cs_select();
    spi_write_blocking(spi_default, buf, 1);
    spi_cs_deselect();
    restore_interrupts(irq_status);
}

uint8_t mcp2515_read_register(uint8_t addr) {
    uint8_t buf[2];
    buf[0] = CAN_READ;
    buf[1] = addr;
    uint8_t data = 0;

    uint32_t irq_status = save_and_disable_interrupts();
    spi_cs_select();
    spi_write_blocking(spi_default, buf, 2);
    spi_read_blocking(spi_default, 0, &data, 1);
    spi_cs_deselect();
    restore_interrupts(irq_status);

    return data;
}

void mcp2515_read_rx_buffer(uint8_t buffer_id, uint8_t *data, uint8_t len) {
    uint8_t cmd = (buffer_id == 0x01) ? 0x94 : 0x90;   // READ RX BUFFER vanaf RXBnSIDH

    uint32_t irq_status = save_and_disable_interrupts();
    spi_cs_select();
    spi_write_blocking(spi_default, &cmd, 1);
    spi_read_blocking(spi_default, 0, data, len);
    spi_cs_deselect();
    restore_interrupts(irq_status);
}

void mcp2515_write_register(uint8_t addr, uint8_t data) {
    uint8_t buf[3];
    buf[0] = CAN_WRITE;
    buf[1] = addr;
    buf[2] = data;

    uint32_t irq_status = save_and_disable_interrupts();
    spi_cs_select();
    spi_write_blocking(spi_default, buf, 3);
    spi_cs_deselect();
    restore_interrupts(irq_status);
}

void mcp2515_load_tx_buffer(uint8_t buffer_id, uint8_t *data, uint8_t len) {
    uint8_t cmd = 0x40;
    switch (buffer_id) {
        case 0x00: cmd = 0x40; break;
        case 0x01: cmd = 0x42; break;
        case 0x02: cmd = 0x44; break;
    }

    uint32_t irq_status = save_and_disable_interrupts();
    spi_cs_select();
    spi_write_blocking(spi_default, &cmd, 1);
    spi_write_blocking(spi_default, data, len);
    spi_cs_deselect();
    restore_interrupts(irq_status);
}

void mcp2515_RTS(uint8_t tx_buf_id) {
    uint8_t data;

    switch (tx_buf_id) {
        case 0x00: data = CAN_RTS_TXB0; break;
        case 0x01: data = CAN_RTS_TXB1; break;
        case 0x02: data = CAN_RTS_TXB2; break;
        default:
            printf("\tInvalid tx_buf_id: 0x%.2X\n", tx_buf_id);
            return;
    }

    uint32_t irq_status = save_and_disable_interrupts();
    spi_cs_select();
    spi_write_blocking(spi_default, &data, 1);
    spi_cs_deselect();
    restore_interrupts(irq_status);
}

uint8_t mcp2515_read_status(void) {
    uint8_t cmd = CAN_RD_STATUS;
    uint8_t rxbuf[1] = { 0 };

    uint32_t irq_status = save_and_disable_interrupts();
    spi_cs_select();
    spi_write_blocking(spi_default, &cmd, 1);
    spi_read_blocking(spi_default, 0, rxbuf, 1);
    spi_cs_deselect();
    restore_interrupts(irq_status);

    return rxbuf[0];
}

uint8_t mcp2515_rx_status(void) {
    uint8_t cmd = CAN_RX_STATUS;
    uint8_t rxbuf[1] = { 0 };

    uint32_t irq_status = save_and_disable_interrupts();
    spi_cs_select();
    spi_write_blocking(spi_default, &cmd, 1);
    spi_read_blocking(spi_default, 0, rxbuf, 1);
    spi_cs_deselect();
    restore_interrupts(irq_status);

    return rxbuf[0];
}

void mcp2515_bit_modify(uint8_t addr, uint8_t mask, uint8_t data) {
    uint8_t buf[4];
    buf[0] = CAN_BIT_MODIFY;
    buf[1] = addr;
    buf[2] = mask;
    buf[3] = data;

    uint32_t irq_status = save_and_disable_interrupts();
    spi_cs_select();
    spi_write_blocking(spi_default, buf, 4);
    spi_cs_deselect();
    restore_interrupts(irq_status);
}

static inline void spi_cs_select(void) {
    asm volatile("nop \n nop \n nop");
    gpio_put(PICO_DEFAULT_SPI_CSN_PIN, 0);
    asm volatile("nop \n nop \n nop");
}

static inline void spi_cs_deselect(void) {
    asm volatile("nop \n nop \n nop");
    gpio_put(PICO_DEFAULT_SPI_CSN_PIN, 1);
    asm volatile("nop \n nop \n nop");
}