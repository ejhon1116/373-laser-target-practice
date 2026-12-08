#ifndef WIRELESS_UART 
#define WIRELESS_UART

#include "XMC4700.h"
#include "cybsp.h"
#include "cy_utils.h"
#include <stdint.h>
#include <sys/types.h>



static const int WIRELESS_UART_RX_IRQn = USIC0_3_IRQn;
static const int WIRELESS_UART_TX_IRQn = USIC0_2_IRQn;

void wireless_uart_init();

bool wireless_uart_read(uint8_t *byte);
bool wireless_uart_write(uint8_t byte);

// ---------------------------------------------------------------------------
// Score / power-up packets (target station -> guns)
//
// The station owns the score. Instead of sending "+1" bytes (where one lost
// byte means a permanently wrong score), it sends both full scores:
//     [type] [p1 score + SCORE_OFFSET] [p2 score + SCORE_OFFSET] [checksum]
// Sending the same totals twice is harmless, so the station sends a packet
// on every hit, re-sends it periodically during the game, and repeats a FINAL
// packet after the game ends.
//
// Every byte after the type is kept in SCORE_OFFSET..SCORE_OFFSET+99, so it can
// never be mistaken for a single-byte command (power-up = 0xAA)
// or a packet type if the type byte is lost.
// ---------------------------------------------------------------------------
#define PKT_SCORE        0xF0  // scores while the game is running
#define PKT_FINAL        0xF1  // final scores, sent after the game ends
#define PKT_POWERUP      0xF2  // rainbow power-up for one player: both data bytes = player number (1 or 2)
#define PKT_START        0xF3  // start (or restart) a game: game length in seconds = byte1 + 100 * byte2
#define PKT_LEN          4     // type + p1 + p2 + checksum
#define SCORE_OFFSET     0x10
#define SCORE_MAX_SENT   99

static inline uint8_t score_pkt_checksum(uint8_t type, uint8_t p1, uint8_t p2)
{
    return (uint8_t)(((uint32_t)type + p1 + 3u * p2) % 100u + SCORE_OFFSET);
}

#endif 