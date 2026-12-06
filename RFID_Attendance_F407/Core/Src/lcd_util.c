/*
 * lcd_util.c
 */

#include "defines.h"
#include "lcd_util.h"
#include "stdio.h"
#include "string.h"

#define LCD_COLS 20 /* F407 board uses a 20x4 LCD2004 */

/* Type text centred on one row, one character every 75 ms. */
static void typeCentered(int row, const char *text) {
	int col = (LCD_COLS - (int) strlen(text)) / 2;

	for (; *text; ++text, ++col) {
		lcd_put_cur(row, col);
		lcd_send_data(*text);
		HAL_Delay(75);
	}
}

void printWelcomeMessage() {
	typeCentered(0, "RFID ATTENDANCE");
	typeCentered(1, "GROUP 25");
	typeCentered(3, "Starting...");
}

void printSerialWaitingMessage() {
	lcd_clear();
	lcd_put_cur(0, 0);
	lcd_send_string("Waiting for");
	lcd_put_cur(1, 0);
	lcd_send_string("Serial connect ");
}

void printSerialWaitingTimer(uint8_t remainSec) {
	char timerBuffer[4];
	sprintf(timerBuffer, "%d", remainSec);
	lcd_put_cur(1, 15);
	lcd_send_string(timerBuffer);
}

void printSerialErrorMessage() {
	lcd_clear();
	lcd_put_cur(0, 0);
	lcd_send_string("Serial FAILED");
	lcd_put_cur(1, 0);
	lcd_send_string("Press reset btn!");
}

void printRfidModeMessage(RFID_Mode rfid_mode) {
	char msgBuffer[16];
	char *rfidModeStr;

	if (rfid_mode == RFID_READ) {
		rfidModeStr = "READ";
	} else {
		rfidModeStr = "SAVE";
	}

	sprintf(msgBuffer, "RFID Mode: %s", rfidModeStr);

	lcd_clear();
	lcd_put_cur(0, 0);
	lcd_send_string(msgBuffer);
	lcd_put_cur(1, 0);
	lcd_send_string("Put your card");
}

void printSerialReadResponse(char *msg) {
	char *pos = strchr(msg, '-');

	lcd_clear();
	if (pos) {
		*pos = '\0';

		lcd_put_cur(0, 0);
		lcd_send_string(msg);
		lcd_put_cur(1, 0);
		lcd_send_string(++pos);
	} else {
		lcd_put_cur(0, 0);
		lcd_send_string("Wrong message");
		lcd_put_cur(1, 0);
		lcd_send_string("Format");
	}

}

void printUserNotFound() {
	lcd_clear();
	lcd_put_cur(0, 0);
	lcd_send_string("Provided UID");
	lcd_put_cur(1, 0);
	lcd_send_string("Not found!");
}

void printSerialSavedUID(char *uid) {
	lcd_clear();
	lcd_put_cur(0, 0);
	lcd_send_string("UID Saved:");
	lcd_put_cur(1, 0);
	lcd_send_string(uid);
}

void printSavingWentWrong() {
	lcd_clear();
	lcd_put_cur(0, 0);
	lcd_send_string("Something went");
	lcd_put_cur(1, 0);
	lcd_send_string("wrong on Save!");
}

void printDuplicateSave() {
	lcd_clear();
	lcd_put_cur(0, 0);
	lcd_send_string("Provided UID");
	lcd_put_cur(1, 0);
	lcd_send_string("Already saved!");
}
