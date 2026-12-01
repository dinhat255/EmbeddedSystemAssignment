#ifndef MFRC522_PORT_H
#define MFRC522_PORT_H

#include "main.h"
#include "defines.h"
#include "MFRC522.h"

extern SPI_HandleTypeDef hspi1;

#define MFRC522_CS_LOW()   HAL_GPIO_WritePin(MFRC522_CS_PORT, MFRC522_CS_PIN, GPIO_PIN_RESET)
#define MFRC522_CS_HIGH()  HAL_GPIO_WritePin(MFRC522_CS_PORT, MFRC522_CS_PIN, GPIO_PIN_SET)

/* Only this file knows how the F103 reaches the reader in Wokwi. */
#if WOKWI_SOFT_SPI
static uint8_t MFRC522_PortTransfer(uint8_t value)
{
	uint8_t received = 0;
	for (uint8_t mask = 0x80; mask != 0; mask >>= 1) {
		HAL_GPIO_WritePin(GPIOA, GPIO_PIN_7,
		                  (value & mask) ? GPIO_PIN_SET : GPIO_PIN_RESET);
		for (volatile uint8_t pause = 0; pause < 10; ++pause) __NOP();
		HAL_GPIO_WritePin(GPIOA, GPIO_PIN_5, GPIO_PIN_SET);
		for (volatile uint8_t pause = 0; pause < 10; ++pause) __NOP();
		if (HAL_GPIO_ReadPin(GPIOA, GPIO_PIN_6) == GPIO_PIN_SET) received |= mask;
		HAL_GPIO_WritePin(GPIOA, GPIO_PIN_5, GPIO_PIN_RESET);
		for (volatile uint8_t pause = 0; pause < 10; ++pause) __NOP();
	}
	return received;
}
#endif

static void MFRC522_PortInitPins(void)
{
	GPIO_InitTypeDef gpio = {0};
	__HAL_RCC_GPIOA_CLK_ENABLE();
	__HAL_RCC_GPIOB_CLK_ENABLE();
	gpio.Pin = MFRC522_CS_PIN;
	gpio.Mode = GPIO_MODE_OUTPUT_PP;
	gpio.Pull = GPIO_NOPULL;
	gpio.Speed = GPIO_SPEED_FREQ_LOW;
	HAL_GPIO_Init(MFRC522_CS_PORT, &gpio);
	MFRC522_CS_HIGH();

#if WOKWI_SOFT_SPI
	gpio.Pin = GPIO_PIN_5 | GPIO_PIN_7;
	HAL_GPIO_Init(GPIOA, &gpio);
	HAL_GPIO_WritePin(GPIOA, GPIO_PIN_5 | GPIO_PIN_7, GPIO_PIN_RESET);
#endif

	gpio.Pin = MFRC522_RST_PIN;
	HAL_GPIO_Init(MFRC522_RST_PORT, &gpio);
	HAL_GPIO_WritePin(MFRC522_RST_PORT, MFRC522_RST_PIN, GPIO_PIN_RESET);
	HAL_Delay(2);
	HAL_GPIO_WritePin(MFRC522_RST_PORT, MFRC522_RST_PIN, GPIO_PIN_SET);
	HAL_Delay(5);
}

static void MFRC522_PortWrite(uint8_t addr, uint8_t value)
{
	uint8_t tx[2] = {(addr << 1) & 0x7E, value};
	MFRC522_CS_LOW();
#if WOKWI_SOFT_SPI
	MFRC522_PortTransfer(tx[0]);
	MFRC522_PortTransfer(tx[1]);
#else
	HAL_SPI_Transmit(MFRC522_SPI, tx, 2, HAL_MAX_DELAY);
#endif
	MFRC522_CS_HIGH();
}

static uint8_t MFRC522_PortRead(uint8_t addr)
{
	uint8_t tx[2] = {((addr << 1) & 0x7E) | 0x80, MFRC522_SPI_FILL};
	uint8_t rx[2] = {0};
	MFRC522_CS_LOW();
#if WOKWI_SOFT_SPI
	rx[0] = MFRC522_PortTransfer(tx[0]);
	rx[1] = MFRC522_PortTransfer(tx[1]);
#else
	HAL_SPI_TransmitReceive(MFRC522_SPI, tx, rx, 2, HAL_MAX_DELAY);
#endif
	MFRC522_CS_HIGH();
	return rx[1];
}

static void MFRC522_PortReadFifo(uint8_t *data, uint8_t length)
{
#if WOKWI_SOFT_SPI
	/* Wokwi advances FIFO for every SPI byte; read it under one CS pulse. */
	MFRC522_CS_LOW();
	MFRC522_PortTransfer(((MFRC522_FIFO_DATA_REG << 1) & 0x7E) | 0x80);
	for (uint8_t i = 0; i < length; ++i) {
		data[i] = MFRC522_PortTransfer(MFRC522_SPI_FILL);
	}
	MFRC522_CS_HIGH();
#else
	for (uint8_t i = 0; i < length; ++i) {
		data[i] = MFRC522_PortRead(MFRC522_FIFO_DATA_REG);
	}
#endif
}

#endif
