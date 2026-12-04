#ifndef MFRC522_PORT_H
#define MFRC522_PORT_H

#include "main.h"
#include "defines.h"
#include "MFRC522.h"

extern SPI_HandleTypeDef hspi1;
extern volatile uint32_t g_rc522_spi_errors;
extern volatile uint32_t g_rc522_spi_status;
extern volatile uint32_t g_rc522_spi_hal_error;

static void MFRC522_PortStatus(HAL_StatusTypeDef status)
{
	g_rc522_spi_status = (uint32_t)status;
	if (status != HAL_OK) {
		g_rc522_spi_errors++;
		g_rc522_spi_hal_error = HAL_SPI_GetError(MFRC522_SPI);
	}
}

#define MFRC522_CS_LOW()   HAL_GPIO_WritePin(MFRC522_CS_PORT, MFRC522_CS_PIN, GPIO_PIN_RESET)
#define MFRC522_CS_HIGH()  HAL_GPIO_WritePin(MFRC522_CS_PORT, MFRC522_CS_PIN, GPIO_PIN_SET)

/* F407 Discovery uses SPI1 and PD7 as the reader's chip select. */
static void MFRC522_PortInitPins(void)
{
	GPIO_InitTypeDef gpio = {0};
	__HAL_RCC_GPIOD_CLK_ENABLE();
	gpio.Pin = MFRC522_CS_PIN;
	gpio.Mode = GPIO_MODE_OUTPUT_PP;
	gpio.Pull = GPIO_NOPULL;
	gpio.Speed = GPIO_SPEED_FREQ_LOW;
	HAL_GPIO_Init(MFRC522_CS_PORT, &gpio);
	MFRC522_CS_HIGH();
}

static void MFRC522_PortWrite(uint8_t addr, uint8_t value)
{
	uint8_t tx[2] = {(addr << 1) & 0x7E, value};
	MFRC522_CS_LOW();
	MFRC522_PortStatus(HAL_SPI_Transmit(MFRC522_SPI, tx, 2, 20U));
	MFRC522_CS_HIGH();
}

static uint8_t MFRC522_PortRead(uint8_t addr)
{
	uint8_t tx[2] = {((addr << 1) & 0x7E) | 0x80, MFRC522_SPI_FILL};
	uint8_t rx[2] = {0};
	MFRC522_CS_LOW();
	MFRC522_PortStatus(HAL_SPI_TransmitReceive(MFRC522_SPI, tx, rx, 2, 20U));
	MFRC522_CS_HIGH();
	return rx[1];
}

static void MFRC522_PortReadFifo(uint8_t *data, uint8_t length)
{
	for (uint8_t i = 0; i < length; ++i) {
		data[i] = MFRC522_PortRead(MFRC522_FIFO_DATA_REG);
	}
}

#endif
