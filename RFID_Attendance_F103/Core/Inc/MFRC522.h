/*
 * MFRC522.h - RC522 (NXP MFRC522) card reader driver
 *
 * Detects an ISO/IEC 14443 type A card and reads its cascade level 1 UID.
 * Register values and command sequences follow the NXP MFRC522 datasheet
 * and ISO/IEC 14443-3. SPI, chip select and reset are board specific and
 * live in mfrc522_port.h. This header and MFRC522.c are identical in the
 * F103 and F407 projects.
 */

#ifndef MFRC522_H
#define MFRC522_H

#include <stdint.h>
#include "main.h"

typedef enum {
	MI_OK = 0,   /* the card answered with a valid frame */
	MI_NOTAGERR, /* the reader timer expired during the exchange */
	MI_ERR       /* no answer, wrong frame length, BCC or reader error */
} MFRC522_Status_t;

/* MFRC522_Check() fills 5 bytes: UID0..UID3 followed by the BCC byte. */
#define MFRC522_UID_FRAME_LEN 5U

/* Needed by mfrc522_port.h for burst FIFO reads. */
#define MFRC522_FIFO_DATA_REG 0x09U
#define MFRC522_SPI_FILL      0x00U

/* Reset the reader, configure its timer and RF front end, enable the antenna. */
void MFRC522_Init(void);

/*
 * Look for a card in the field. On MI_OK, id[0..4] holds the UID and BCC and
 * the card has been sent HLTA. id must point to at least 5 bytes.
 */
MFRC522_Status_t MFRC522_Check(uint8_t *id);

/*
 * Read VersionReg (0x37): 0x91 or 0x92 for NXP MFRC522 v1/v2; clones often
 * return 0x88, 0x12 or 0xB2. 0x00 or 0xFF means the SPI link does not work.
 */
uint8_t MFRC522_ReadVersion(void);

/* Startup SPI check; the timer reload register is restored before returning. */
typedef struct {
	uint8_t version[8];
	uint8_t mode;
	uint8_t tx_control;
	uint8_t readback_55;
	uint8_t readback_aa;
	uint32_t passed;
} MFRC522_Diagnostics;
void MFRC522_Diagnose(MFRC522_Diagnostics *out);

#endif /* MFRC522_H */
