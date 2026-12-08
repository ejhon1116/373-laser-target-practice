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

#endif 