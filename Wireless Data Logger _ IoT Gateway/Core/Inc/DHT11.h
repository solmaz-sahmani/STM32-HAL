
#ifndef DHT11_H
#define DHT11_H

#ifdef __cplusplus
extern "C" {
#endif

#include "main.h"
#include <stdint.h>

#define DHT11_PORT   GPIOA
#define DHT11_PIN    GPIO_PIN_1

/*
typedef struct {
    GPIO_TypeDef *port;
    uint16_t      pin;

    uint8_t humidity_int;
    uint8_t humidity_dec;
    uint8_t temperature_int;
    uint8_t temperature_dec;
    uint8_t checksum;
} DHT11_HandleTypeDef;
*/
/* ---------------------------------------------------------------------- */
/* ---------------------------------------------------------------------- */
typedef enum {
    DHT11_OK = 0,
    DHT11_ERROR_TIMEOUT,
    DHT11_ERROR_CHECKSUM
} DHT11_StatusTypeDef;

/* ---------------------------------------------------------------------- */
/* ---------------------------------------------------------------------- */
void delay_us(uint16_t us);

DHT11_StatusTypeDef DHT11_ReadData(uint8_t *temperature, uint8_t *humidity);


#ifdef __cplusplus
}
#endif

#endif
