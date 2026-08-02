/**
 * @file    nrf24.c
 * @brief   پیاده‌سازی درایور nRF24L01 (حالت TX ساده، polling نه interrupt)
 */

#include "nrf24.h"
#include <stdio.h>
/* توجه: hspi1 در main.c تعریف شده و پایین همین فایل با extern معرفی می‌شود */

/* به‌جای HAL_MAX_DELAY از یک تایم‌اوت مشخص (میلی‌ثانیه) استفاده می‌کنیم
   تا در صورت مشکل سخت‌افزاری، برنامه برای همیشه گیر نکند */
#define NRF24_SPI_TIMEOUT_MS   50

/* شمارنده خطای SPI؛ برای دیباگ از بیرون این فایل هم قابل خواندن است */
uint32_t NRF24_SpiErrorCount = 0;

static void NRF24_CheckSpiStatus(HAL_StatusTypeDef st, const char *where)
{
    if (st != HAL_OK)
    {
        NRF24_SpiErrorCount++;
        printf("SPI error at %s (code=%d)\r\n", where, (int)st);
    }
}

/* ---- آدرس رجیسترهای اصلی nRF24L01 (طبق دیتاشیت) ---- */
#define NRF24_REG_CONFIG        0x00
#define NRF24_REG_EN_AA         0x01
#define NRF24_REG_EN_RXADDR     0x02
#define NRF24_REG_SETUP_AW      0x03
#define NRF24_REG_SETUP_RETR    0x04
#define NRF24_REG_RF_CH         0x05
#define NRF24_REG_RF_SETUP      0x06
#define NRF24_REG_STATUS        0x07
#define NRF24_REG_TX_ADDR       0x10
#define NRF24_REG_RX_ADDR_P0    0x0A
#define NRF24_REG_RX_PW_P0      0x11
#define NRF24_REG_FIFO_STATUS   0x17

/* ---- دستورات SPI ---- */
#define NRF24_CMD_R_REGISTER    0x00
#define NRF24_CMD_W_REGISTER    0x20
#define NRF24_CMD_W_TX_PAYLOAD  0xA0
#define NRF24_CMD_FLUSH_TX      0xE1
#define NRF24_CMD_FLUSH_RX      0xE2
#define NRF24_CMD_NOP           0xFF

/* ---- بیت‌های رجیستر STATUS ---- */
#define NRF24_STATUS_TX_DS      (1 << 5)
#define NRF24_STATUS_MAX_RT     (1 << 4)

extern SPI_HandleTypeDef hspi1;

/* ==========================================================================
 *  توابع کمکی سطح پایین SPI
 * ========================================================================== */
static void NRF24_CSN_Low(void)  { HAL_GPIO_WritePin(NRF_CSN_GPIO_Port, NRF_CSN_Pin, GPIO_PIN_RESET); }
static void NRF24_CSN_High(void) { HAL_GPIO_WritePin(NRF_CSN_GPIO_Port, NRF_CSN_Pin, GPIO_PIN_SET);   }
static void NRF24_CE_Low(void)   { HAL_GPIO_WritePin(NRF_CE_GPIO_Port,  NRF_CE_Pin,  GPIO_PIN_RESET); }
static void NRF24_CE_High(void)  { HAL_GPIO_WritePin(NRF_CE_GPIO_Port,  NRF_CE_Pin,  GPIO_PIN_SET);   }

static uint8_t NRF24_WriteReg(uint8_t reg, uint8_t value)
{
    uint8_t status = 0;
    uint8_t cmd = NRF24_CMD_W_REGISTER | reg;
    HAL_StatusTypeDef st;

    NRF24_CSN_Low();
    st = HAL_SPI_TransmitReceive(&hspi1, &cmd, &status, 1, NRF24_SPI_TIMEOUT_MS);
    NRF24_CheckSpiStatus(st, "WriteReg-cmd");
    st = HAL_SPI_Transmit(&hspi1, &value, 1, NRF24_SPI_TIMEOUT_MS);
    NRF24_CheckSpiStatus(st, "WriteReg-value");
    NRF24_CSN_High();

    return status;
}

static uint8_t NRF24_ReadReg(uint8_t reg)
{
    uint8_t cmd = NRF24_CMD_R_REGISTER | reg;
    uint8_t status = 0, value = 0;
    uint8_t dummy = NRF24_CMD_NOP;
    HAL_StatusTypeDef st;

    NRF24_CSN_Low();
    st = HAL_SPI_TransmitReceive(&hspi1, &cmd, &status, 1, NRF24_SPI_TIMEOUT_MS);
    NRF24_CheckSpiStatus(st, "ReadReg-cmd");
    st = HAL_SPI_TransmitReceive(&hspi1, &dummy, &value, 1, NRF24_SPI_TIMEOUT_MS);
    NRF24_CheckSpiStatus(st, "ReadReg-value");
    NRF24_CSN_High();

    return value;
}

static void NRF24_WriteRegMulti(uint8_t reg, uint8_t *data, uint8_t len)
{
    uint8_t cmd = NRF24_CMD_W_REGISTER | reg;
    HAL_StatusTypeDef st;

    NRF24_CSN_Low();
    st = HAL_SPI_Transmit(&hspi1, &cmd, 1, NRF24_SPI_TIMEOUT_MS);
    NRF24_CheckSpiStatus(st, "WriteRegMulti-cmd");
    st = HAL_SPI_Transmit(&hspi1, data, len, NRF24_SPI_TIMEOUT_MS);
    NRF24_CheckSpiStatus(st, "WriteRegMulti-data");
    NRF24_CSN_High();
}

static void NRF24_SendCmd(uint8_t cmd)
{
    HAL_StatusTypeDef st;
    NRF24_CSN_Low();
    st = HAL_SPI_Transmit(&hspi1, &cmd, 1, NRF24_SPI_TIMEOUT_MS);
    NRF24_CheckSpiStatus(st, "SendCmd");
    NRF24_CSN_High();
}

/* ==========================================================================
 *  API عمومی
 * ========================================================================== */
void NRF24_Init(uint8_t *tx_addr, uint8_t channel)
{
    NRF24_CE_Low();
    NRF24_CSN_High();
    HAL_Delay(100); /* زمان بوت شدن ماژول طبق دیتاشیت >= 100ms */

    NRF24_WriteReg(NRF24_REG_CONFIG, 0x00);     /* پاور خاموش، PRIM_RX=0 (حالت TX) */
    NRF24_WriteReg(NRF24_REG_EN_AA, 0x01);      /* Auto-ACK روی پایپ 0 فعال (برای ارسال مطمئن) */
    NRF24_WriteReg(NRF24_REG_EN_RXADDR, 0x01);  /* پایپ 0 برای دریافت ACK لازم است */
    NRF24_WriteReg(NRF24_REG_SETUP_AW, 0x03);   /* طول آدرس = 5 بایت */
    NRF24_WriteReg(NRF24_REG_SETUP_RETR, 0x2F); /* تاخیر 750us، حداکثر 15 بار تلاش مجدد */
    NRF24_WriteReg(NRF24_REG_RF_CH, channel);   /* کانال رادیویی */
    NRF24_WriteReg(NRF24_REG_RF_SETUP, 0x06);   /* نرخ داده 1Mbps، توان خروجی 0dBm */

    NRF24_WriteRegMulti(NRF24_REG_TX_ADDR, tx_addr, NRF24_ADDR_WIDTH);
    NRF24_WriteRegMulti(NRF24_REG_RX_ADDR_P0, tx_addr, NRF24_ADDR_WIDTH); /* برای دریافت ACK */
    NRF24_WriteReg(NRF24_REG_RX_PW_P0, 32);

    NRF24_SendCmd(NRF24_CMD_FLUSH_TX);
    NRF24_SendCmd(NRF24_CMD_FLUSH_RX);

    /* پاک کردن پرچم‌های وضعیت قبلی */
    NRF24_WriteReg(NRF24_REG_STATUS, NRF24_STATUS_TX_DS | NRF24_STATUS_MAX_RT);

    /* روشن کردن پاور در حالت TX
       بیت‌ها: PWR_UP=1, PRIM_RX=0, CRCO=1, EN_CRC=1 (CRC دو بایتی)
       نکته مهم: چون Auto-ACK (EN_AA) فعاله، CRC هم باید حتماً روشن باشد
       وگرنه مکانیزم تایید دریافت (ACK) اصلاً کار نمی‌کند. */
    NRF24_WriteReg(NRF24_REG_CONFIG, 0x0E);
    HAL_Delay(5); /* زمان گذار از Power-Down به Standby-I */
}

uint8_t NRF24_Transmit(uint8_t *data, uint8_t len)
{
    uint8_t payload[32] = {0};
    uint8_t status;
    uint32_t timeout;

    if (len > 32) len = 32;
    for (uint8_t i = 0; i < len; i++) payload[i] = data[i];

    NRF24_SendCmd(NRF24_CMD_FLUSH_TX);

    /* نوشتن پیلود در FIFO ارسال */
    uint8_t cmd = NRF24_CMD_W_TX_PAYLOAD;
    HAL_StatusTypeDef st;
    NRF24_CSN_Low();
    st = HAL_SPI_Transmit(&hspi1, &cmd, 1, NRF24_SPI_TIMEOUT_MS);
    NRF24_CheckSpiStatus(st, "Transmit-cmd");
    st = HAL_SPI_Transmit(&hspi1, payload, 32, NRF24_SPI_TIMEOUT_MS);
    NRF24_CheckSpiStatus(st, "Transmit-payload");
    NRF24_CSN_High();

    /* پالس CE برای شروع ارسال (حداقل 10us طبق دیتاشیت) */
    NRF24_CE_High();
    HAL_Delay(1); /* بیشتر از حداقل لازم، برای اطمینان */
    NRF24_CE_Low();

    /* منتظر ماندن برای TX_DS یا MAX_RT با محدودیت زمانی */
    timeout = HAL_GetTick();
    do {
        status = NRF24_ReadReg(NRF24_REG_STATUS);
        if ((HAL_GetTick() - timeout) > 100) {
            return 0; /* timeout کلی، چیزی جواب نداد */
        }
    } while (!(status & (NRF24_STATUS_TX_DS | NRF24_STATUS_MAX_RT)));

    /* پاک کردن پرچم‌ها برای ارسال بعدی */
    NRF24_WriteReg(NRF24_REG_STATUS, NRF24_STATUS_TX_DS | NRF24_STATUS_MAX_RT);

    if (status & NRF24_STATUS_MAX_RT) {
        NRF24_SendCmd(NRF24_CMD_FLUSH_TX);
        return 0; /* گیرنده ACK نفرستاد */
    }

    return 1; /* موفق */
}
