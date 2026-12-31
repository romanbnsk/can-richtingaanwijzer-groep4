/* *************************************************
Basic MCP2515 CAN library. Rx and Tx of CAN frames

Connections:
MCP2515         PICO            (pin)
---------------------------------------------------------
Vcc     <-->    Vbus            (#40)
GND     <-->    GND             (#38 or other ground pin)
CS      <-->    SPI0_CSn        (#22 / GP17)
SO      <-->    SPI0_RX         (#21 / GP16)
SI      <-->    SPI0_TX         (#25 / GP19)
SCK     <-->    SPI0_SCK        (#24 / GP18)
INT     <-->    GPIO_21         (#27 / GP21)
***************************************************/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "pico/stdlib.h"
#include "pico/binary_info.h"
#include "pico/util/queue.h"
#include "hardware/gpio.h"
#include "hardware/spi.h"
#include "hardware/sync.h"
#include "mcp2515_regs.h"
#include "mcp2515.h"

// Kristalfrequentie van de CAN-module
#define MCP2515_KRISTAL_MHZ 8

// Bittiming: 250 kbit/s
#if MCP2515_KRISTAL_MHZ == 8
#define MCP2515_CNF1 0x00
#elif MCP2515_KRISTAL_MHZ == 16
#define MCP2515_CNF1 0x01
#else
#error "MCP2515_KRISTAL_MHZ moet 8 of 16 zijn"
#endif

#define MCP2515_CNF2 0xBC
#define MCP2515_CNF3 0x01

static inline void spi_cs_select(void);
static inline void spi_cs_deselect(void);

// CAN-callbackfuncties
void (*can_rx_fp)(CAN_DATA_FRAME_STRUCT *) = NULL;
void (*can_tx_fp)(CAN_DATA_FRAME_STRUCT *) = NULL;
void (*can_err_fp)(CAN_ERR_FRAME_STRUCT *) = NULL;

// Ontvangstfilter
static uint32_t filter_id = 0;
static uint32_t filter_masker = 0;

// Registeradressen van de zes filters
static const uint8_t FILTER_REGS[6] = {
    RXF0SIDH,
    RXF1SIDH,
    RXF2SIDH,
    RXF3SIDH,
    RXF4SIDH,
    RXF5SIDH
};

// CAN initialiseren
void can_init(uint8_t mode)
{
    // SPI0 op 100 kHz
    spi_init(spi0, 100000);

    spi_set_format(
        spi0,
        8,
        SPI_CPOL_1,
        SPI_CPHA_1,
        SPI_MSB_FIRST
    );

    gpio_set_function(
        PICO_DEFAULT_SPI_RX_PIN,
        GPIO_FUNC_SPI
    );

    gpio_set_function(
        PICO_DEFAULT_SPI_SCK_PIN,
        GPIO_FUNC_SPI
    );

    gpio_set_function(
        PICO_DEFAULT_SPI_TX_PIN,
        GPIO_FUNC_SPI
    );

    bi_decl(bi_3pins_with_func(
        PICO_DEFAULT_SPI_RX_PIN,
        PICO_DEFAULT_SPI_TX_PIN,
        PICO_DEFAULT_SPI_SCK_PIN,
        GPIO_FUNC_SPI
    ));

    gpio_init(PICO_DEFAULT_SPI_CSN_PIN);
    gpio_set_dir(PICO_DEFAULT_SPI_CSN_PIN, GPIO_OUT);
    gpio_put(PICO_DEFAULT_SPI_CSN_PIN, 1);

    bi_decl(bi_1pin_with_name(
        PICO_DEFAULT_SPI_CSN_PIN,
        "spi CS"
    ));

    // Interrupt op GP21
    gpio_set_irq_enabled_with_callback(
        21,
        GPIO_IRQ_EDGE_FALL,
        true,
        &mcp2515_callback
    );

    mcp2515_init(mode);
}

// Extended CAN-frame versturen
uint8_t can_tx_extended_data_frame(
    CAN_DATA_FRAME_STRUCT *frame
)
{
    uint8_t err = 0;
    uint8_t tx_buf_id = 0;

    uint8_t status = mcp2515_read_status();

    if (!(status & 0x04))
    {
        tx_buf_id = 0x00;
    }
    else if (!(status & 0x10))
    {
        tx_buf_id = 0x01;
    }
    else if (!(status & 0x40))
    {
        tx_buf_id = 0x02;
    }
    else
    {
        err = 1;
    }

    if (err == 0)
    {
        uint8_t buf[14] = {0};

        uint8_t datalen =
            frame->datalen <= 8 ? frame->datalen : 8;

        buf[0] = (uint8_t)(
            (frame->id << 3) >> 24
        );

        buf[1] = (uint8_t)(
            (((frame->id << 3) |
            (frame->id & 0x00030000)) >> 16)
            | EXIDE
        );

        buf[2] = (uint8_t)(frame->id >> 8);
        buf[3] = (uint8_t)(frame->id);
        buf[4] = datalen;

        for (uint8_t idx = 0; idx < datalen; idx++)
        {
            buf[5 + idx] = frame->data[idx];
        }

        mcp2515_load_tx_buffer(
            tx_buf_id,
            buf,
            13
        );

        mcp2515_RTS(tx_buf_id);
    }
    else
    {
        printf("Error finding free transmitbuffer\n");
    }

    return err;
}

// Ontvangstfilter instellen
void can_set_filter(uint32_t id, uint32_t masker)
{
    filter_id = id;
    filter_masker = masker;
}

// Extended CAN-ID naar registers schrijven
void mcp2515_schrijf_id(
    uint8_t adres,
    uint32_t id,
    bool exide
)
{
    mcp2515_write_register(
        adres,
        (uint8_t)(id >> 21)
    );

    mcp2515_write_register(
        adres + 1,
        (uint8_t)(
            ((id >> 13) & 0xE0)
            | (exide ? EXIDE : 0)
            | ((id >> 16) & 0x03)
        )
    );

    mcp2515_write_register(
        adres + 2,
        (uint8_t)(id >> 8)
    );

    mcp2515_write_register(
        adres + 3,
        (uint8_t)id
    );
}

// Ontvangstcallback registreren
void can_set_rx_handler(
    void (*f)(CAN_DATA_FRAME_STRUCT *)
)
{
    if (f != NULL)
    {
        can_rx_fp = f;
    }
}

// Zendcallback registreren
void can_set_tx_handler(
    void (*f)(CAN_DATA_FRAME_STRUCT *)
)
{
    if (f != NULL)
    {
        can_tx_fp = f;
    }
}

// Foutcallback registreren
void can_set_err_handler(
    void (*f)(CAN_ERR_FRAME_STRUCT *)
)
{
    if (f != NULL)
    {
        can_err_fp = f;
    }
}

// MCP2515 initialiseren
void mcp2515_init(uint8_t mode)
{
    mcp2515_reset();
    sleep_ms(10);

    // Ontvangstfilters instellen
    bool filter_aan = (filter_masker != 0);

    mcp2515_schrijf_id(
        RXM0SIDH,
        filter_masker,
        false
    );

    mcp2515_schrijf_id(
        RXM1SIDH,
        filter_masker,
        false
    );

    for (uint8_t i = 0; i < 6; i++)
    {
        mcp2515_schrijf_id(
            FILTER_REGS[i],
            filter_id,
            true
        );
    }

    uint8_t rxm = filter_aan ? 0x00 : RXM;

    mcp2515_bit_modify(RXB0CTRL, RXM, rxm);
    mcp2515_bit_modify(RXB1CTRL, RXM, rxm);

    // Bitrate instellen op 250 kbit/s
    mcp2515_write_register(CNF1, MCP2515_CNF1);
    mcp2515_write_register(CNF2, MCP2515_CNF2);
    mcp2515_write_register(CNF3, MCP2515_CNF3);

    // Interrupts activeren
    mcp2515_write_register(
        CANINTE,
        MERRE | ERRIE | RX1IE | RX0IE
    );

    // Gewenste bedrijfsmodus instellen
    mcp2515_write_register(CANCTRL, mode);

    uint8_t dummy = mcp2515_read_register(CANSTAT);

    if (mode != (dummy & 0xE0))
    {
        printf("Error setting mode!\n");

        mcp2515_write_register(CANCTRL, mode);
    }
}

// Interruptcallback
void mcp2515_callback(uint gpio, uint32_t events)
{
    (void)gpio;
    (void)events;

    uint8_t status =
        mcp2515_read_register(CANINTF);

    uint8_t buf[14];

    while (status & (RX0IF | RX1IF | ERRIF | MERRF))
    {
        // Ontvangen CAN-berichten verwerken
        if ((status & RX0IF) || (status & RX1IF))
        {
            if (status & RX0IF)
            {
                mcp2515_read_rx_buffer(0, buf, 14);
            }
            else
            {
                mcp2515_read_rx_buffer(1, buf, 14);
            }

            CAN_DATA_FRAME_STRUCT frame = {0};

            if (buf[1] & 0x08)
            {
                // Extended CAN-ID (29 bits)
                uint8_t b3 = (buf[0] >> 3);

                uint8_t b2 =
                    (buf[0] << 5)
                    | ((buf[1] & 0xE0) >> 3)
                    | (buf[1] & 0x03);

                uint8_t b1 = buf[2];
                uint8_t b0 = buf[3];

                frame.id =
                    ((uint32_t)b3 << 24)
                    | ((uint32_t)b2 << 16)
                    | ((uint32_t)b1 << 8)
                    | b0;
            }
            else
            {
                // Standard CAN-ID (11 bits)
                frame.id =
                    (buf[0] << 3)
                    | (buf[1] >> 5);
            }

            frame.datalen =
                (buf[4] & 0x0F) <= 8
                ? (buf[4] & 0x0F)
                : 8;

            for (
                uint8_t idx = 0;
                idx < frame.datalen;
                idx++
            )
            {
                frame.data[idx] = buf[5 + idx];
            }

            if (can_rx_fp != NULL)
            {
                can_rx_fp(&frame);
            }
        }

        // CAN-fouten verwerken
        if (status & (ERRIF | MERRF))
        {
            CAN_ERR_FRAME_STRUCT err;

            err.rTEC =
                mcp2515_read_register(TEC);

            err.rREC =
                mcp2515_read_register(REC);

            err.rEFLG =
                mcp2515_read_register(EFLG);

            err.rCANINTF = status;

            mcp2515_bit_modify(
                EFLG,
                0xC0,
                0x00
            );

            mcp2515_bit_modify(
                CANINTF,
                ERRIF | MERRF,
                0x00
            );

            if (can_err_fp != NULL)
            {
                can_err_fp(&err);
            }
        }

        status = mcp2515_read_register(CANINTF);
    }
}

// MCP2515 resetten
void mcp2515_reset(void)
{
    uint8_t buf[] = {CAN_RESET};

    uint32_t irq_status =
        save_and_disable_interrupts();

    spi_cs_select();

    spi_write_blocking(spi_default, buf, 1);

    spi_cs_deselect();

    restore_interrupts(irq_status);
}

// Register uitlezen
uint8_t mcp2515_read_register(uint8_t addr)
{
    uint8_t buf[2];

    buf[0] = CAN_READ;
    buf[1] = addr;

    uint8_t data = 0;

    uint32_t irq_status =
        save_and_disable_interrupts();

    spi_cs_select();

    spi_write_blocking(spi_default, buf, 2);
    spi_read_blocking(spi_default, 0, &data, 1);

    spi_cs_deselect();

    restore_interrupts(irq_status);

    return data;
}

// Ontvangstbuffer uitlezen
void mcp2515_read_rx_buffer(
    uint8_t buffer_id,
    uint8_t *data,
    uint8_t len
)
{
    uint8_t cmd = 0x90;

    switch (buffer_id)
    {
        case 0x00:
            cmd = 0x90;
            break;

        case 0x01:
            cmd = 0x94;
            break;
    }

    uint32_t irq_status =
        save_and_disable_interrupts();

    spi_cs_select();

    spi_write_blocking(spi_default, &cmd, 1);
    spi_read_blocking(spi_default, 0, data, len);

    spi_cs_deselect();

    restore_interrupts(irq_status);
}

// Register schrijven
void mcp2515_write_register(
    uint8_t addr,
    uint8_t data
)
{
    uint8_t buf[3];

    buf[0] = CAN_WRITE;
    buf[1] = addr;
    buf[2] = data;

    uint32_t irq_status =
        save_and_disable_interrupts();

    spi_cs_select();

    spi_write_blocking(spi_default, buf, 3);

    spi_cs_deselect();

    restore_interrupts(irq_status);
}

// Zendbuffer vullen
void mcp2515_load_tx_buffer(
    uint8_t buffer_id,
    uint8_t *data,
    uint8_t len
)
{
    uint8_t cmd = 0x40;

    switch (buffer_id)
    {
        case 0x00:
            cmd = 0x40;
            break;

        case 0x01:
            cmd = 0x42;
            break;

        case 0x02:
            cmd = 0x44;
            break;
    }

    uint32_t irq_status =
        save_and_disable_interrupts();

    spi_cs_select();

    spi_write_blocking(spi_default, &cmd, 1);
    spi_write_blocking(spi_default, data, len);

    spi_cs_deselect();

    restore_interrupts(irq_status);
}

// Verzenden starten
void mcp2515_RTS(uint8_t tx_buf_id)
{
    uint8_t err = 0;
    uint8_t data = 0x00;

    switch (tx_buf_id)
    {
        case 0x00:
            data = CAN_RTS_TXB0;
            break;

        case 0x01:
            data = CAN_RTS_TXB1;
            break;

        case 0x02:
            data = CAN_RTS_TXB2;
            break;

        default:
            err = 1;

            printf(
                "Invalid tx_buf_id: 0x%.2X (%u)\n",
                tx_buf_id,
                (unsigned)tx_buf_id
            );

            break;
    }

    if (!err)
    {
        uint32_t irq_status =
            save_and_disable_interrupts();

        spi_cs_select();

        spi_write_blocking(
            spi_default,
            &data,
            1
        );

        spi_cs_deselect();

        restore_interrupts(irq_status);
    }
}

// Status uitlezen
uint8_t mcp2515_read_status(void)
{
    uint8_t txbuf[3] = {
        CAN_RD_STATUS,
        0x00,
        0x00
    };

    uint8_t rxbuf[2] = {0};

    uint32_t irq_status =
        save_and_disable_interrupts();

    spi_cs_select();

    spi_write_blocking(spi_default, txbuf, 3);
    spi_read_blocking(spi_default, 0, rxbuf, 2);

    spi_cs_deselect();

    restore_interrupts(irq_status);

    return rxbuf[0];
}

// Ontvangststatus uitlezen
uint8_t mcp2515_rx_status(void)
{
    uint8_t txbuf[3] = {
        CAN_RX_STATUS,
        0x00,
        0x00
    };

    uint8_t rxbuf[2] = {0};

    uint32_t irq_status =
        save_and_disable_interrupts();

    spi_cs_select();

    spi_write_blocking(spi_default, txbuf, 3);
    spi_read_blocking(spi_default, 0, rxbuf, 2);

    spi_cs_deselect();

    restore_interrupts(irq_status);

    return rxbuf[0];
}

// Registerbits aanpassen
void mcp2515_bit_modify(
    uint8_t addr,
    uint8_t mask,
    uint8_t data
)
{
    uint8_t buf[4];

    buf[0] = CAN_BIT_MODIFY;
    buf[1] = addr;
    buf[2] = mask;
    buf[3] = data;

    uint32_t irq_status =
        save_and_disable_interrupts();

    spi_cs_select();

    spi_write_blocking(spi_default, buf, 4);

    spi_cs_deselect();

    restore_interrupts(irq_status);
}

// Chip Select activeren
static inline void spi_cs_select(void)
{
    asm volatile("nop \n nop \n nop");

    gpio_put(PICO_DEFAULT_SPI_CSN_PIN, 0);

    asm volatile("nop \n nop \n nop");
}

// Chip Select deactiveren
static inline void spi_cs_deselect(void)
{
    asm volatile("nop \n nop \n nop");

    gpio_put(PICO_DEFAULT_SPI_CSN_PIN, 1);

    asm volatile("nop \n nop \n nop");
}