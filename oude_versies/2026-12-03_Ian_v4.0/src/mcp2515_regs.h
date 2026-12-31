/* *************************************************

MCP2515 registers, bits and SPI instructions


v2.0    2026-11-19: Initial version

***************************************************/

#ifndef MCP2515_REGS_INC
#define MCP2515_REGS_INC

/* ---------- Control / status registers ---------- */
#define CANSTAT         0x0E
#define CANCTRL         0x0F
#define TEC             0x1C
#define REC             0x1D
#define CNF3            0x28
#define CNF2            0x29
#define CNF1            0x2A
#define CANINTE         0x2B
#define CANINTF         0x2C
#define EFLG            0x2D

/* ---------- Acceptance masks (RXM0 = RXB0, RXM1 = RXB1) ---------- */
#define RXM0SIDH        0x20
#define RXM0SIDL        0x21
#define RXM0EID8        0x22
#define RXM0EID0        0x23
#define RXM1SIDH        0x24
#define RXM1SIDL        0x25
#define RXM1EID8        0x26
#define RXM1EID0        0x27

/* ---------- Transmit / receive buffer control ---------- */
#define TXB0CTRL        0x30
#define TXB1CTRL        0x40
#define TXB2CTRL        0x50
#define RXB0CTRL        0x60
#define RXB1CTRL        0x70

/* ---------- Bits TXBnCTRL ---------- */
#define TXREQ           0x08

/* ---------- Bits RXBnCTRL ---------- */
#define RXM_RCV_ALL     0x60    /* filters/masks uit: alles ontvangen */
#define BUKT            0x04    /* RXB0 vol -> rollover naar RXB1     */

/* ---------- Bits CANCTRL ---------- */
#define REQOP           0xE0
#define ABAT            0x10

/* ---------- REQOP: bedrijfsmodes ---------- */
#define REQOP_NORMAL    0x00
#define REQOP_SLEEP     0x20
#define REQOP_LOOPBACK  0x40
#define REQOP_LISTEN    0x60
#define REQOP_CONFIG    0x80

/* ---------- Bits CANINTE (interrupt enable) ---------- */
#define RX0IE           0x01
#define RX1IE           0x02
#define TX0IE           0x04
#define ERRIE           0x20
#define WAKIE           0x40
#define MERRE           0x80

/* ---------- Bits CANINTF (interrupt flags) ---------- */
#define RX0IF           0x01
#define RX1IF           0x02
#define TX0IF           0x04
#define ERRIF           0x20
#define WAKIF           0x40
#define MERRF           0x80

/* ---------- Bits EFLG (error flags) ---------- */
#define EWARN           0x01
#define RXWAR           0x02
#define TXWAR           0x04
#define RXEP            0x08
#define TXEP            0x10
#define TXBO            0x20
#define RX0OVR          0x40
#define RX1OVR          0x80

/* ---------- Bits in SIDL ---------- */
#define EXIDE           0x08    /* extended identifier (29 bit) */

/* ---------- SPI instructies (tabel 12-1) ---------- */
#define CAN_RESET       0xC0
#define CAN_READ        0x03
#define CAN_WRITE       0x02
#define CAN_RTS         0x80
#define CAN_RTS_TXB0    0x81
#define CAN_RTS_TXB1    0x82
#define CAN_RTS_TXB2    0x84
#define CAN_RD_STATUS   0xA0
#define CAN_BIT_MODIFY  0x05
#define CAN_RX_STATUS   0xB0
#define CAN_LOAD_TX     0x40    /* + 0x00 TXB0, 0x02 TXB1, 0x04 TXB2 */
#define CAN_READ_RX     0x90    /* + 0x00 RXB0, 0x04 RXB1             */

#endif
