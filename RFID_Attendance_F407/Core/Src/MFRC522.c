/*
 * MFRC522.c - RC522 (NXP MFRC522) card reader driver
 *
 * Card detection is the ISO/IEC 14443-3 type A sequence:
 *   REQA (7-bit short frame)  -> 2-byte ATQA
 *   SEL CL1 + NVB 0x20        -> UID0..UID3 + BCC
 *   HLTA + CRC_A              -> no answer expected
 * All register access goes through the board's mfrc522_port.h.
 */

#include <string.h>
#include "MFRC522.h"
#include "mfrc522_port.h"

/* ---- Reader registers (datasheet section 9) --------------------------- */
enum {
	REG_COMMAND        = 0x01,
	REG_COM_IEN        = 0x02,
	REG_COM_IRQ        = 0x04,
	REG_DIV_IRQ        = 0x05,
	REG_ERROR          = 0x06,
	REG_FIFO_DATA      = MFRC522_FIFO_DATA_REG,
	REG_FIFO_LEVEL     = 0x0A,
	REG_CONTROL        = 0x0C,
	REG_BIT_FRAMING    = 0x0D,
	REG_MODE           = 0x11,
	REG_TX_CONTROL     = 0x14,
	REG_TX_ASK         = 0x15,
	REG_CRC_RESULT_MSB = 0x21,
	REG_CRC_RESULT_LSB = 0x22,
	REG_RF_CFG         = 0x26,
	REG_T_MODE         = 0x2A,
	REG_T_PRESCALER    = 0x2B,
	REG_T_RELOAD_HI    = 0x2C,
	REG_T_RELOAD_LO    = 0x2D,
	REG_VERSION        = 0x37,
};

/* ---- Reader commands (CommandReg) ------------------------------------- */
enum {
	CMD_IDLE       = 0x00,
	CMD_CALC_CRC   = 0x03,
	CMD_TRANSCEIVE = 0x0C,
	CMD_SOFT_RESET = 0x0F,
};

/* ---- Register bits ---------------------------------------------------- */
#define COM_IRQ_SET1          0x80U /* ComIrqReg: write 0 = clear marked bits */
#define COM_IRQ_RX            0x20U
#define COM_IRQ_IDLE          0x10U
#define COM_IRQ_TIMER         0x01U
#define COM_IRQ_DONE          (COM_IRQ_RX | COM_IRQ_IDLE | COM_IRQ_TIMER)

/* IRqInv | Tx | Rx | Idle | LoAlert | Err | Timer interrupt enables */
#define COM_IEN_TRANSCEIVE    0xF7U

#define DIV_IRQ_CRC           0x04U
#define FIFO_LEVEL_FLUSH      0x80U
#define BIT_FRAMING_START     0x80U
#define CONTROL_RX_LAST_BITS  0x07U
#define TX_CONTROL_TX1_TX2    0x03U

/* BufferOvfl | CollErr | ParityErr | ProtocolErr */
#define ERROR_FATAL           0x1BU

/* ---- Reader configuration written by MFRC522_Init() ------------------- */
#define T_MODE_AUTO_PRESC_HI  0x8DU /* TAuto=1, prescaler high nibble 0xD */
#define T_PRESCALER_LO        0x3EU /* prescaler 0xD3E: about 2 kHz timer  */
#define T_RELOAD_LO           30U   /* reload 30 ticks: about 15 ms timeout */
#define T_RELOAD_HI           0U
#define RF_CFG_GAIN_48DB      0x70U
#define TX_ASK_FORCE_100      0x40U
#define MODE_CRC_PRESET_6363  0x3DU

#define RESET_SETTLE_MS       50U
#define IRQ_POLL_LIMIT        2000U
#define CRC_POLL_LIMIT        255U
#define FIFO_READ_MAX         16U

/* ---- Card (PICC) commands and frame sizes ----------------------------- */
#define PICC_REQA             0x26U
#define PICC_SEL_CL1          0x93U
#define PICC_NVB_NO_UID       0x20U
#define PICC_HLTA             0x50U

#define REQA_TX_BITS          0x07U /* REQA is a 7-bit short frame */
#define ATQA_BITS             16U

/* ---- Register helpers ------------------------------------------------- */
static uint8_t reg_get(uint8_t reg)
{
	return MFRC522_PortRead(reg);
}

static void reg_put(uint8_t reg, uint8_t value)
{
	MFRC522_PortWrite(reg, value);
}

/* Read-modify-write: one read followed by one write. */
static void reg_update(uint8_t reg, uint8_t set_bits, uint8_t clear_bits)
{
	uint8_t value = reg_get(reg);
	reg_put(reg, (uint8_t)((value & (uint8_t)~clear_bits) | set_bits));
}

static void fifo_load(const uint8_t *data, uint8_t length)
{
	for (uint8_t k = 0; k < length; ++k) {
		reg_put(REG_FIFO_DATA, data[k]);
	}
}

/* ---- Reader operations ------------------------------------------------ */

/* Compute CRC_A over data with the reader's coprocessor; out[0] = LSB. */
static void reader_crc_a(const uint8_t *data, uint8_t length, uint8_t out[2])
{
	uint8_t div_irq;
	uint8_t polls = 0;

	/* Interrupt flags are cleared by writing one with Set2 (bit 7) clear. */
	reg_put(REG_DIV_IRQ, DIV_IRQ_CRC);
	reg_put(REG_COMMAND, CMD_IDLE);
	reg_update(REG_FIFO_LEVEL, FIFO_LEVEL_FLUSH, 0);
	fifo_load(data, length);
	reg_put(REG_COMMAND, CMD_CALC_CRC);

	do {
		div_irq = reg_get(REG_DIV_IRQ);
		++polls;
	} while (polls < CRC_POLL_LIMIT && (div_irq & DIV_IRQ_CRC) == 0);

	out[0] = reg_get(REG_CRC_RESULT_LSB);
	out[1] = reg_get(REG_CRC_RESULT_MSB);
}

/*
 * Send tx_len bytes to the card and collect its answer into rx (up to
 * FIFO_READ_MAX bytes). rx_bits receives the answer length in bits; it is
 * left untouched when the reader never signals completion.
 */
static MFRC522_Status_t reader_transceive(const uint8_t *tx, uint8_t tx_len,
		uint8_t *rx, uint16_t *rx_bits)
{
	uint8_t irq;
	uint16_t polls = 0;

	reg_put(REG_COM_IEN, COM_IEN_TRANSCEIVE);
	reg_update(REG_COM_IRQ, 0, COM_IRQ_SET1);
	reg_update(REG_FIFO_LEVEL, FIFO_LEVEL_FLUSH, 0);
	reg_put(REG_COMMAND, CMD_IDLE);
	fifo_load(tx, tx_len);
	reg_put(REG_COMMAND, CMD_TRANSCEIVE);
	reg_update(REG_BIT_FRAMING, BIT_FRAMING_START, 0);

	do {
		irq = reg_get(REG_COM_IRQ);
		++polls;
	} while (polls < IRQ_POLL_LIMIT && (irq & COM_IRQ_DONE) == 0);

	reg_update(REG_BIT_FRAMING, 0, BIT_FRAMING_START);

	if (polls >= IRQ_POLL_LIMIT) {
		return MI_ERR;
	}
	if (reg_get(REG_ERROR) & ERROR_FATAL) {
		return MI_ERR;
	}

	uint8_t fifo_bytes = reg_get(REG_FIFO_LEVEL);
	uint8_t last_bits = reg_get(REG_CONTROL) & CONTROL_RX_LAST_BITS;
	int total_bits = (last_bits != 0) ? (fifo_bytes - 1) * 8 + last_bits
	                                  : fifo_bytes * 8;
	*rx_bits = (uint16_t)total_bits;

	uint8_t to_read = fifo_bytes;
	if (to_read == 0) {
		to_read = 1;
	} else if (to_read > FIFO_READ_MAX) {
		to_read = FIFO_READ_MAX;
	}
	MFRC522_PortReadFifo(rx, to_read);

	return (irq & COM_IRQ_TIMER) ? MI_NOTAGERR : MI_OK;
}

/* ---- Card operations -------------------------------------------------- */

static MFRC522_Status_t card_request(uint8_t *frame)
{
	uint16_t bits;

	reg_put(REG_BIT_FRAMING, REQA_TX_BITS);
	frame[0] = PICC_REQA;
	if (reader_transceive(frame, 1, frame, &bits) != MI_OK || bits != ATQA_BITS) {
		return MI_ERR;
	}
	return MI_OK;
}

static MFRC522_Status_t card_read_uid(uint8_t *frame)
{
	uint16_t bits;
	MFRC522_Status_t result;

	reg_put(REG_BIT_FRAMING, 0x00);
	frame[0] = PICC_SEL_CL1;
	frame[1] = PICC_NVB_NO_UID;
	result = reader_transceive(frame, 2, frame, &bits);
	if (result == MI_OK) {
		if (bits != MFRC522_UID_FRAME_LEN * 8U || frame[0] == 0x88U) {
			return MI_ERR; /* unsupported cascade UID, or incomplete frame */
		}
		uint8_t bcc = frame[0] ^ frame[1] ^ frame[2] ^ frame[3];
		if (bcc != frame[4]) {
			result = MI_ERR;
		}
	}
	return result;
}

static void card_halt(void)
{
	uint8_t frame[FIFO_READ_MAX] = { PICC_HLTA, 0x00 };
	uint16_t bits;

	reader_crc_a(frame, 2, &frame[2]);
	(void)reader_transceive(frame, 4, frame, &bits);
}

/* ---- Public API ------------------------------------------------------- */

void MFRC522_Init(void)
{
	MFRC522_PortInitPins();

	reg_put(REG_COMMAND, CMD_SOFT_RESET);
	HAL_Delay(RESET_SETTLE_MS);

	reg_put(REG_T_MODE, T_MODE_AUTO_PRESC_HI);
	reg_put(REG_T_PRESCALER, T_PRESCALER_LO);
	reg_put(REG_T_RELOAD_LO, T_RELOAD_LO);
	reg_put(REG_T_RELOAD_HI, T_RELOAD_HI);
	reg_put(REG_RF_CFG, RF_CFG_GAIN_48DB);
	reg_put(REG_TX_ASK, TX_ASK_FORCE_100);
	reg_put(REG_MODE, MODE_CRC_PRESET_6363);

	/* Both antenna drivers must be enabled, including after a partial setup. */
	reg_update(REG_TX_CONTROL, TX_CONTROL_TX1_TX2, 0);
}

uint8_t MFRC522_ReadVersion(void)
{
	return reg_get(REG_VERSION);
}

void MFRC522_Diagnose(MFRC522_Diagnostics *out)
{
	uint8_t saved = reg_get(REG_T_RELOAD_LO);
	out->passed = 1U;
	for (uint8_t i = 0; i < 8U; ++i) {
		out->version[i] = MFRC522_ReadVersion();
		if (out->version[i] == 0U || out->version[i] == 0xFFU ||
				out->version[i] != out->version[0]) {
			out->passed = 0U;
		}
	}
	out->mode = reg_get(REG_MODE);
	out->tx_control = reg_get(REG_TX_CONTROL);
	reg_put(REG_T_RELOAD_LO, 0x55U);
	out->readback_55 = reg_get(REG_T_RELOAD_LO);
	reg_put(REG_T_RELOAD_LO, 0xAAU);
	out->readback_aa = reg_get(REG_T_RELOAD_LO);
	reg_put(REG_T_RELOAD_LO, saved);
	if (out->readback_55 != 0x55U || out->readback_aa != 0xAAU) {
		out->passed = 0U;
	}
}

MFRC522_Status_t MFRC522_Check(uint8_t *id)
{
	/* Work in a FIFO-sized buffer so a long answer cannot overrun id. */
	uint8_t frame[FIFO_READ_MAX];
	MFRC522_Status_t result;

	memcpy(frame, id, MFRC522_UID_FRAME_LEN);
	result = card_request(frame);
	if (result == MI_OK) {
		result = card_read_uid(frame);
	}
	memcpy(id, frame, MFRC522_UID_FRAME_LEN);

	if (result == MI_OK) {
		card_halt(); /* a failed scan must not put the card to sleep */
	}
	return result;
}
