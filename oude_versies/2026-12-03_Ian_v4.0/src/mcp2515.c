/* *************************************************

MCP2515 CAN library - Rx and Tx of CAN 2.0 frames

Opzet volgens het lesvoorbeeld pico/mcp2515_ex (D. Kroeske):
  - SPI0 op de standaardpinnen, mode 1,1, 100 kHz
  - INT op GPIO 21, ontvangst en fouten via callbacks
  - 250 kbit/s (8 MHz kristal)
Klasafspraak "Voorstel CAN-afspraken tractornetwerk":
  - samplepunt 87,5%: CNF1 0x00, CNF2 0xBC, CNF3 0x01 (16 TQ van 250 ns)
  - 11-bit standaard frames: can_tx_standard_data_frame()
    (can_tx_extended_data_frame() uit het lesvoorbeeld blijft beschikbaar)
Aanvullingen t.o.v. het lesvoorbeeld:
  - standaard-ID wordt goed uitgelezen (SIDH << 3 | SIDL >> 5)
  - extended-ID: bits 17..16 apart in SIDL, zodat elk 29-bit ID klopt
  - mode-check vergelijkt (CANSTAT & 0xE0) en wacht tot de mode actief is
  - error-callback werkt: ERRIF/MERRF en overflow-vlaggen worden gewist
  - de interrupt-afhandeling herhaalt tot INT weer hoog is

v2.0    2026-11-19: Initial version
v3.0    2026-11-26: Bit-timing 87,5% en zenden met 11-bit ID (klasafspraak)

***************************************************/

#include <stdio.h>
#include "pico/stdlib.h"
#include "pico/binary_info.h"
#include "hardware/gpio.h"
#include "hardware/spi.h"
#include "hardware/sync.h"
#include "mcp2515_regs.h"
#include "mcp2515.h"

//
static inline void spi_cs_select(void);
static inline void spi_cs_deselect(void);
static void mcp2515_handle_int(void);

// CAN function pointers
static void (*can_rx_fp)(CAN_DATA_FRAME_STRUCT *) = NULL;
static void (*can_err_fp)(CAN_ERR_FRAME_STRUCT *) = NULL;

/* ************************************************************** */
uint8_t can_init(uint8_t mode)
/*
short   : Init SPI, INT-pin en MCP2515
inputs  : mode = REQOP_NORMAL (echte bus) of REQOP_LOOPBACK (testen)
outputs : 0 = ok, 1 = MCP2515 reageert niet of mode niet gezet
notes   : Pinnen: zie mcp2515.h
Version : v2.0
***************************************************************** */
{
    // Init SPI (mode 1,1 zoals in het lesvoorbeeld)
    spi_init(spi_default, MCP2515_SPI_BAUD);
    spi_set_format(spi_default, 8, SPI_CPOL_1, SPI_CPHA_1, SPI_MSB_FIRST);
    gpio_set_function(PICO_DEFAULT_SPI_RX_PIN, GPIO_FUNC_SPI);
    gpio_set_function(PICO_DEFAULT_SPI_SCK_PIN, GPIO_FUNC_SPI);
    gpio_set_function(PICO_DEFAULT_SPI_TX_PIN, GPIO_FUNC_SPI);
    bi_decl(bi_3pins_with_func(PICO_DEFAULT_SPI_RX_PIN, PICO_DEFAULT_SPI_TX_PIN, PICO_DEFAULT_SPI_SCK_PIN, GPIO_FUNC_SPI));

    gpio_init(PICO_DEFAULT_SPI_CSN_PIN);
    gpio_set_dir(PICO_DEFAULT_SPI_CSN_PIN, GPIO_OUT);
    gpio_put(PICO_DEFAULT_SPI_CSN_PIN, 1);
    bi_decl(bi_1pin_with_name(PICO_DEFAULT_SPI_CSN_PIN, "spi CS"));

    // INT-pin als ingang
    gpio_init(MCP2515_INT_PIN);
    gpio_set_dir(MCP2515_INT_PIN, GPIO_IN);
    gpio_pull_up(MCP2515_INT_PIN);
    bi_decl(bi_1pin_with_name(MCP2515_INT_PIN, "mcp2515 INT"));

    // Init mcp2515
    uint8_t err = mcp2515_init(mode);

    // Setup interrupt handler for mcp2515 interrupts (pas na init: INT is dan hoog)
    gpio_set_irq_enabled_with_callback(MCP2515_INT_PIN, GPIO_IRQ_EDGE_FALL, true, &mcp2515_callback);

    return err;
}

/* ************************************************************** */
uint8_t can_tx_extended_data_frame(CAN_DATA_FRAME_STRUCT *frame)
/*
short   : Transmit CAN 2.0B dataframe met 29-bit identifier
inputs  : frame (id, datalen 0..8, data)
outputs : 0 = ok, 1 = geen vrije zendbuffer
notes   : Zoekt de eerste vrije buffer van de drie (TXB0..TXB2)
Version : v2.0
***************************************************************** */
{
    uint8_t err = 0, tx_buf_id = 0;

    // Find free transmitbuffer (out of 3): READ STATUS bit 2, 4, 6 = TXREQ
    uint8_t status = mcp2515_read_status();
    if( !(status & 0x04) ) {
        tx_buf_id = 0x00;
    } else if( !(status & 0x10) ) {
        tx_buf_id = 0x01;
    } else if( !(status & 0x40) ) {
        tx_buf_id = 0x02;
    } else {
        err = 1;    // geen vrije zendbuffer
    }

    if( 0 == err ) {
        uint8_t buf[13];
        uint32_t id = frame->id & 0x1FFFFFFF;
        uint8_t datalen = frame->datalen <= 8 ? frame->datalen : 8;

        buf[0] = (uint8_t)(id >> 21);                                   // TXBnSIDH: ID28..21
        buf[1] = (uint8_t)(((id >> 13) & 0xE0) | EXIDE | ((id >> 16) & 0x03)); // TXBnSIDL: ID20..18, EXIDE, ID17..16
        buf[2] = (uint8_t)(id >> 8);                                    // TXBnEID8: ID15..8
        buf[3] = (uint8_t)(id);                                         // TXBnEID0: ID7..0
        buf[4] = datalen;                                               // TXBnDLC, RTR = 0

        for(uint8_t idx = 0; idx < datalen; idx++) {
            buf[5+idx] = frame->data[idx];
        }

        // Write to CAN controller ... and request transmit
        mcp2515_load_tx_buffer(tx_buf_id, buf, 5 + datalen);
        mcp2515_RTS(tx_buf_id);
    }

    return err;
}

/* ************************************************************** */
uint8_t can_tx_standard_data_frame(CAN_DATA_FRAME_STRUCT *frame)
/*
short   : Transmit CAN 2.0A dataframe met 11-bit identifier
inputs  : frame (id 0x000..0x7FF, datalen 0..8, data)
outputs : 0 = ok, 1 = geen vrije zendbuffer
notes   : Klasafspraak: standaard 11-bit ID's
Version : v3.0
***************************************************************** */
{
    uint8_t err = 0, tx_buf_id = 0;

    // Find free transmitbuffer (out of 3): READ STATUS bit 2, 4, 6 = TXREQ
    uint8_t status = mcp2515_read_status();
    if( !(status & 0x04) ) {
        tx_buf_id = 0x00;
    } else if( !(status & 0x10) ) {
        tx_buf_id = 0x01;
    } else if( !(status & 0x40) ) {
        tx_buf_id = 0x02;
    } else {
        err = 1;    // geen vrije zendbuffer
    }

    if( 0 == err ) {
        uint8_t buf[13];
        uint16_t id = frame->id & 0x7FF;
        uint8_t datalen = frame->datalen <= 8 ? frame->datalen : 8;

        buf[0] = (uint8_t)(id >> 3);            // TXBnSIDH: ID10..3
        buf[1] = (uint8_t)((id & 0x07) << 5);   // TXBnSIDL: ID2..0, EXIDE = 0
        buf[2] = 0;                             // TXBnEID8: niet gebruikt
        buf[3] = 0;                             // TXBnEID0: niet gebruikt
        buf[4] = datalen;                       // TXBnDLC, RTR = 0

        for(uint8_t idx = 0; idx < datalen; idx++) {
            buf[5+idx] = frame->data[idx];
        }

        mcp2515_load_tx_buffer(tx_buf_id, buf, 5 + datalen);
        mcp2515_RTS(tx_buf_id);
    }

    return err;
}

/* ************************************************************** */
void can_set_rx_handler( void (*f)(CAN_DATA_FRAME_STRUCT *) )
/*
short   : Registreer de functie die bij elk ontvangen frame wordt aangeroepen
inputs  : f = callback
outputs :
notes   : Wordt aangeroepen vanuit de interrupt: houd hem kort
Version : v2.0
***************************************************************** */
{
    if( f != NULL ) {
        can_rx_fp = f;
    }
}

/* ************************************************************** */
void can_set_err_handler( void (*f)(CAN_ERR_FRAME_STRUCT *) )
/*
short   : Registreer de functie die bij een busfout wordt aangeroepen
inputs  : f = callback
outputs :
notes   : Wordt aangeroepen vanuit de interrupt: houd hem kort
Version : v2.0
***************************************************************** */
{
    if( f != NULL ) {
        can_err_fp = f;
    }
}

/* ************************************************************** */
void can_service(void)
/*
short   : Vangnet voor een gemiste dalende flank op INT
inputs  :
outputs :
notes   : INT blijft laag zolang er een vlag staat. Kwam er geen nieuwe
          flank, dan handelen we het hier alsnog af. Roep periodiek aan.
Version : v2.0
***************************************************************** */
{
    uint32_t irq_status = save_and_disable_interrupts();
    if( 0 == gpio_get(MCP2515_INT_PIN) ) {
        mcp2515_handle_int();
    }
    restore_interrupts(irq_status);
}

/* ************************************************************** */
void can_read_errors(CAN_ERR_FRAME_STRUCT *err)
/*
short   : Lees TEC, REC, EFLG en CANINTF
inputs  :
outputs : err
notes   :
Version : v2.0
***************************************************************** */
{
    err->rTEC     = mcp2515_read_register(TEC);
    err->rREC     = mcp2515_read_register(REC);
    err->rEFLG    = mcp2515_read_register(EFLG);
    err->rCANINTF = mcp2515_read_register(CANINTF);
}

/* ************************************************************** */
uint8_t mcp2515_init(uint8_t mode)
/*
short   : Reset en configureer de MCP2515
inputs  : mode = REQOP_NORMAL of REQOP_LOOPBACK
outputs : 0 = ok, 1 = fout
notes   : 250 kbit/s bij 8 MHz kristal: TQ = 2 x (BRP+1) / 8 MHz = 250 ns,
          16 TQ per bit = 4 us. Sync 1 + Prop 2 + PS1 7 + PS2 6, sample 62,5%
Version : v2.0
***************************************************************** */
{
    // Reset CAN controller -> configuratiemode
    mcp2515_reset();
    sleep_ms(10);

    // Controle: CANSTAT.OPMOD moet 100 (config) zijn
    if( (mcp2515_read_register(CANSTAT) & REQOP) != REQOP_CONFIG ) {
        printf("MCP2515 reageert niet (CANSTAT=0x%.2X)\n", mcp2515_read_register(CANSTAT));
        return 1;
    }

    // Bit-timing 250 kbit/s (gelijk aan het lesvoorbeeld)
    // 250 kbit/s bij 8 MHz: 1 sync + 5 prop + 8 PS1 + 2 PS2 = 16 TQ x 250 ns = 4 us
    // samplepunt na 14 van 16 TQ = 87,5% (klasafspraak). 16 MHz-kristal: CNF1 = 0x01
    mcp2515_write_register(CNF1, 0x00);
    mcp2515_write_register(CNF2, 0xBC);
    mcp2515_write_register(CNF3, 0x01);
    if( mcp2515_read_register(CNF2) != 0xBC ) {
        printf("Schrijven CNF2 mislukt\n");
        return 1;
    }

    // Ontvangst: filters/masks uit (alles ontvangen), RXB0 loopt over naar RXB1
    mcp2515_write_register(RXB0CTRL, RXM_RCV_ALL | BUKT);
    mcp2515_write_register(RXB1CTRL, RXM_RCV_ALL);

    // Interrupts on rx buffers and errors
    mcp2515_write_register(CANINTF, 0x00);
    mcp2515_write_register(EFLG, 0x00);
    mcp2515_write_register(CANINTE, MERRE | ERRIE | RX1IE | RX0IE);

    // Set mode (REQOP_NORMAL or REQOP_LOOPBACK for development)
    return mcp2515_set_mode(mode);
}

/* ************************************************************** */
uint8_t mcp2515_set_mode(uint8_t mode)
/*
short   : Zet de bedrijfsmode en controleer of hij actief wordt
inputs  : mode = REQOP_xxx
outputs : 0 = ok, 1 = mode niet overgenomen
notes   : De chip wisselt pas als de bus vrij is: max. 10 ms wachten
Version : v2.0
***************************************************************** */
{
    mcp2515_bit_modify(CANCTRL, REQOP, mode);

    for(uint8_t i = 0; i < 10; i++) {
        if( (mcp2515_read_register(CANSTAT) & REQOP) == mode ) {
            return 0;
        }
        sleep_ms(1);
    }
    printf("Error setting mode!\n");
    return 1;
}

/* ************************************************************** */
void mcp2515_callback(uint gpio, uint32_t events)
/*
short   : GPIO-interrupt: INT van de MCP2515 werd laag
inputs  : gpio, events (van de Pico SDK)
outputs :
notes   :
Version : v2.0
***************************************************************** */
{
    if( gpio == MCP2515_INT_PIN && (events & GPIO_IRQ_EDGE_FALL) ) {
        mcp2515_handle_int();
    }
}

/* ************************************************************** */
static void mcp2515_handle_int(void)
/*
short   : Lees ontvangen frames en fouten, roep de callbacks aan
inputs  :
outputs :
notes   : Herhaalt tot alle vlaggen weg zijn (INT weer hoog), max. 8 keer
Version : v2.0
***************************************************************** */
{
    for(uint8_t loop = 0; loop < 8; loop++) {

        uint8_t status = mcp2515_read_register(CANINTF);
        if( 0 == (status & (RX0IF | RX1IF | ERRIF | MERRF)) ) {
            break;
        }

        // ---- Ontvangen frame(s) ----
        if( status & (RX0IF | RX1IF) ) {
            uint8_t buf[13];

            // READ RX BUFFER wist RXnIF zelf bij CS hoog
            mcp2515_read_rx_buffer((status & RX0IF) ? 0 : 1, buf, 13);

            CAN_DATA_FRAME_STRUCT frame;
            if( buf[1] & EXIDE ) {
                // Extended ID: SIDH = ID28..21, SIDL = ID20..18 + ID17..16, EID8, EID0
                frame.id = ((uint32_t)buf[0] << 21)
                         | ((uint32_t)(buf[1] & 0xE0) << 13)
                         | ((uint32_t)(buf[1] & 0x03) << 16)
                         | ((uint32_t)buf[2] << 8)
                         |  (uint32_t)buf[3];
            } else {
                // Standard ID: SIDH = ID10..3, SIDL bit 7..5 = ID2..0
                frame.id = ((uint32_t)buf[0] << 3) | (buf[1] >> 5);
            }

            // Get datalength (clip to max. 8 bytes)
            frame.datalen = (buf[4] & 0x0F) <= 8 ? (buf[4] & 0x0F) : 8;
            for(uint8_t idx = 0; idx < frame.datalen; idx++) {
                frame.data[idx] = buf[5+idx];
            }

            // Inform caller
            if( can_rx_fp != NULL ) {
                can_rx_fp(&frame);
            }
        }

        // ---- Busfouten ----
        if( status & (ERRIF | MERRF) ) {
            CAN_ERR_FRAME_STRUCT err;
            can_read_errors(&err);

            // Vlaggen wissen, anders blijft INT laag
            mcp2515_bit_modify(EFLG, RX0OVR | RX1OVR, 0x00);
            mcp2515_bit_modify(CANINTF, ERRIF | MERRF, 0x00);

            if( can_err_fp != NULL ) {
                can_err_fp(&err);
            }
        }
    }
}

/* ************************************************************** */
void mcp2515_reset(void)
/*
short   : SPI RESET-instructie: alle registers naar standaardwaarde
inputs  :
outputs :
notes   : Chip staat daarna in configuratiemode
Version : v2.0
***************************************************************** */
{
    uint8_t buf[] = { CAN_RESET };

    uint32_t irq_status = save_and_disable_interrupts();
    spi_cs_select();
    spi_write_blocking(spi_default, buf, 1);
    spi_cs_deselect();
    restore_interrupts(irq_status);
}

/* ************************************************************** */
uint8_t mcp2515_read_register(uint8_t addr)
/*
short   : Lees één register
inputs  : addr
outputs : inhoud van het register
notes   : READ: instructie, adres, dan 1 byte terug
Version : v2.0
***************************************************************** */
{
    uint8_t buf[2] = { CAN_READ, addr };
    uint8_t data;

    uint32_t irq_status = save_and_disable_interrupts();
    spi_cs_select();
    spi_write_blocking(spi_default, buf, 2);
    spi_read_blocking(spi_default, 0, &data, 1);
    spi_cs_deselect();
    restore_interrupts(irq_status);

    return data;
}

/* ************************************************************** */
void mcp2515_read_rx_buffer(uint8_t buffer_id, uint8_t *data, uint8_t len)
/*
short   : Lees ontvangstbuffer vanaf RXBnSIDH
inputs  : buffer_id 0 of 1, len (13 = SIDH t/m D7)
outputs : data
notes   : READ RX BUFFER wist de bijbehorende RXnIF als CS hoog gaat
Version : v2.0
***************************************************************** */
{
    uint8_t cmd = (buffer_id == 0) ? CAN_READ_RX : (CAN_READ_RX | 0x04);

    uint32_t irq_status = save_and_disable_interrupts();
    spi_cs_select();
    spi_write_blocking(spi_default, &cmd, 1);
    spi_read_blocking(spi_default, 0, data, len);
    spi_cs_deselect();
    restore_interrupts(irq_status);
}

/* ************************************************************** */
void mcp2515_write_register(uint8_t addr, uint8_t data)
/*
short   : Schrijf één register
inputs  : addr, data
outputs :
notes   : WRITE: instructie, adres, data
Version : v2.0
***************************************************************** */
{
    uint8_t buf[3] = { CAN_WRITE, addr, data };

    uint32_t irq_status = save_and_disable_interrupts();
    spi_cs_select();
    spi_write_blocking(spi_default, buf, 3);
    spi_cs_deselect();
    restore_interrupts(irq_status);
}

/* ************************************************************** */
void mcp2515_load_tx_buffer(uint8_t buffer_id, uint8_t *data, uint8_t len)
/*
short   : Vul zendbuffer vanaf TXBnSIDH
inputs  : buffer_id 0..2, data (SIDH, SIDL, EID8, EID0, DLC, D0..), len
outputs :
notes   : LOAD TX BUFFER 0x40 / 0x42 / 0x44
Version : v2.0
***************************************************************** */
{
    uint8_t cmd = CAN_LOAD_TX | (uint8_t)(buffer_id << 1);

    uint32_t irq_status = save_and_disable_interrupts();
    spi_cs_select();
    spi_write_blocking(spi_default, &cmd, 1);
    spi_write_blocking(spi_default, data, len);
    spi_cs_deselect();
    restore_interrupts(irq_status);
}

/* ************************************************************** */
void mcp2515_RTS(uint8_t tx_buf_id)
/*
short   : Request To Send voor een zendbuffer
inputs  : tx_buf_id 0..2
outputs :
notes   : RTS 0x81 / 0x82 / 0x84
Version : v2.0
***************************************************************** */
{
    uint8_t data;

    switch(tx_buf_id) {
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

/* ************************************************************** */
uint8_t mcp2515_read_status(void)
/*
short   : READ STATUS: snelle status van rx/tx-buffers
inputs  :
outputs : bit0 RX0IF, bit1 RX1IF, bit2 TXB0 TXREQ, bit3 TX0IF,
          bit4 TXB1 TXREQ, bit5 TX1IF, bit6 TXB2 TXREQ, bit7 TX2IF
notes   :
Version : v2.0
***************************************************************** */
{
    uint8_t cmd = CAN_RD_STATUS;
    uint8_t data;

    uint32_t irq_status = save_and_disable_interrupts();
    spi_cs_select();
    spi_write_blocking(spi_default, &cmd, 1);
    spi_read_blocking(spi_default, 0, &data, 1);
    spi_cs_deselect();
    restore_interrupts(irq_status);

    return data;
}

/* ************************************************************** */
void mcp2515_bit_modify(uint8_t addr, uint8_t mask, uint8_t data)
/*
short   : Wijzig alleen de bits in mask
inputs  : addr, mask, data
outputs :
notes   : BIT MODIFY: instructie, adres, mask, data (datasheet fig. 12-6)
Version : v2.0
***************************************************************** */
{
    uint8_t buf[4] = { CAN_BIT_MODIFY, addr, mask, data };

    uint32_t irq_status = save_and_disable_interrupts();
    spi_cs_select();
    spi_write_blocking(spi_default, buf, 4);
    spi_cs_deselect();
    restore_interrupts(irq_status);
}

/* ************************************************************** */
static inline void spi_cs_select(void)
{
    asm volatile("nop \n nop \n nop");
    gpio_put(PICO_DEFAULT_SPI_CSN_PIN, 0);  // Active low
    asm volatile("nop \n nop \n nop");
}

/* ************************************************************** */
static inline void spi_cs_deselect(void)
{
    asm volatile("nop \n nop \n nop");
    gpio_put(PICO_DEFAULT_SPI_CSN_PIN, 1);
    asm volatile("nop \n nop \n nop");
}
