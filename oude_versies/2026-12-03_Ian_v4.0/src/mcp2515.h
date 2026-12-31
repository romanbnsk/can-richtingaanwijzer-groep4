/*

MCP2515 CAN library - Rx and Tx of CAN 2.0 frames
Opzet en namen volgens het lesvoorbeeld pico/mcp2515_ex.

*/

#ifndef MCP2515_INC
#define MCP2515_INC

#include <stdint.h>
#include "pico/stdlib.h"

/*
MCP2515         PICO                    (pin)
---------------------------------------------------------
Vcc    <-->     Vbus                    (#40)
GND    <-->     GND                     (#38)
CS     <-->     SPI0_CSn  / GP17        (#22)
SO     <-->     SPI0_RX   / GP16        (#21)  
SI     <-->     SPI0_TX   / GP19        (#25)
SCK    <-->     SPI0_SCK  / GP18        (#24)
INT    <-->     GPIO_21                 (#27)  
*/
#define MCP2515_INT_PIN     21
#define MCP2515_SPI_BAUD    100000      /* 100 kHz, SPI mode 1,1 */

typedef struct {
    uint32_t id;
    uint8_t  datalen;
    uint8_t  data[8];
} CAN_DATA_FRAME_STRUCT;

typedef struct {
    uint8_t rTEC;
    uint8_t rREC;
    uint8_t rEFLG;
    uint8_t rCANINTF;
} CAN_ERR_FRAME_STRUCT;

// Init CAN bus (mode: REQOP_NORMAL of REQOP_LOOPBACK). Return 0 = ok, 1 = fout
uint8_t can_init(uint8_t mode);

// Transmit dataframe (29-bit extended id). Return 0 = ok, 1 = geen vrije zendbuffer
uint8_t can_tx_extended_data_frame(CAN_DATA_FRAME_STRUCT *frame);
uint8_t can_tx_standard_data_frame(CAN_DATA_FRAME_STRUCT *frame);

// CAN callbacks
void can_set_rx_handler( void (*f)(CAN_DATA_FRAME_STRUCT *) );
void can_set_err_handler( void (*f)(CAN_ERR_FRAME_STRUCT *) );

// Vangnet: handel berichten af als INT laag staat maar er geen flank kwam
void can_service(void);

// Foutentellers uitlezen (ook zonder error-interrupt)
void can_read_errors(CAN_ERR_FRAME_STRUCT *err);

// MCP2515 helper functions
void    mcp2515_reset(void);
uint8_t mcp2515_init(uint8_t mode);
uint8_t mcp2515_set_mode(uint8_t mode);
uint8_t mcp2515_read_register(uint8_t addr);
void    mcp2515_read_rx_buffer(uint8_t buffer_id, uint8_t *data, uint8_t len);
void    mcp2515_write_register(uint8_t addr, uint8_t data);
void    mcp2515_load_tx_buffer(uint8_t buffer_id, uint8_t *data, uint8_t len);
void    mcp2515_RTS(uint8_t tx_buf_id);
uint8_t mcp2515_read_status(void);
void    mcp2515_bit_modify(uint8_t addr, uint8_t mask, uint8_t data);
void    mcp2515_callback(uint gpio, uint32_t events);

#endif