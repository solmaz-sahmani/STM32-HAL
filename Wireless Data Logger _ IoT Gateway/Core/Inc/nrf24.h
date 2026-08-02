#ifndef NRF24_H
#define NRF24_H

#ifdef __cplusplus
extern "C" {
#endif

#include "main.h"
#include <stdint.h>


#define NRF24_ADDR_WIDTH   5

void NRF24_Init(uint8_t *tx_addr, uint8_t channel);

uint8_t NRF24_Transmit(uint8_t *data, uint8_t len);

#ifdef __cplusplus
}
#endif

#endif
