#include "wireless_uart.h"
#include "XMC4700.h"
#include "cycfg_peripherals.h"
#include "xmc_uart.h"
#include "xmc_usic.h"
#include <stdbool.h>

#define BUFFER_SIZE 64

typedef struct {
    uint8_t buffer[BUFFER_SIZE];
    volatile size_t end;  
    volatile size_t start;  
} ring_buffer_t;

bool ring_buffer_push(ring_buffer_t* buf, uint8_t val) {
    if(buf->end - buf->start >= BUFFER_SIZE) return false;
    buf->buffer[buf->end % BUFFER_SIZE] = val;
    buf->end++;
    return true;
}

bool ring_buffer_pop(ring_buffer_t* buf, uint8_t* val) {
    if(buf->end == buf->start) return false;
    *val = buf->buffer[buf->start % BUFFER_SIZE];
    buf->start++;

    return true;
}

ring_buffer_t rx_buffer, tx_buffer;

void wireless_uart_init() {
    NVIC_EnableIRQ(WIRELESS_UART_RX_IRQn);
    NVIC_EnableIRQ(WIRELESS_UART_TX_IRQn);
}

volatile bool tx_busy = false;

void USIC0_3_IRQHandler(void) {
    while(!XMC_USIC_CH_RXFIFO_IsEmpty(WIRELESS_UART_HW)) {
        uint8_t byte = (uint8_t)XMC_UART_CH_GetReceivedData(WIRELESS_UART_HW);
        ring_buffer_push(&rx_buffer, byte); 
    }
}

void USIC0_2_IRQHandler(void) {
    tx_busy = true;
    if (tx_buffer.end - tx_buffer.start > 0) {
        uint8_t val;
        while(!ring_buffer_pop(&tx_buffer, &val));
        XMC_USIC_CH_WriteToTBUF(WIRELESS_UART_HW, val);
    } else {
        tx_busy = false;
    }
}

bool wireless_uart_read(uint8_t *byte) {
    return ring_buffer_pop(&rx_buffer, byte); 
}

bool wireless_uart_write(uint8_t byte) {
    NVIC_DisableIRQ(WIRELESS_UART_TX_IRQn);
    bool ok = ring_buffer_push(&tx_buffer, byte);
    if (ok && !tx_busy) USIC0_2_IRQHandler();
    NVIC_EnableIRQ(WIRELESS_UART_TX_IRQn);
    return ok;
}