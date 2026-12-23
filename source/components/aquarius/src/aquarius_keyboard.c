// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      aquarius_keyboard.c
//      Purpose :   The Aquarius+'s keyboard : the key matrix, and the keyboard buffer.
//      Date :      23rd December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#include <string.h>
#include "aquarius_module_local.h"

#define BUFFER_SIZE     (16)                                                        // It holds one less.

static uint8_t matrix[8];                                                           // Each row, 0 bits are keys down.
static uint8_t buffer[BUFFER_SIZE];                                                 // The characters typed
static int readIndex = 0,writeIndex = 0;
static int mode = 0;                                                                // AQKEY_ values

/**
 * @brief      No keys down, and none typed.
 */
void AQKeyboardReset(void) {
    memset(matrix,0xFF,sizeof(matrix));
    readIndex = writeIndex = 0;
}

/**
 * @brief      Read the matrix.
 *
 * @param[in]  rows  The high half of the address : each 0 bit reads a row.
 *
 * @return     The rows together, 0 bits for keys down.
 */
uint8_t AQKeyboardRead(uint8_t rows) {
    uint8_t data = 0xFF;
    for (int i = 0;i < 8;i++) if (!(rows & (1 << i))) data &= matrix[i];
    return data;
}

/**
 * @brief      Take the next character typed.
 *
 * @return     The character, or 0 if there is none.
 */
uint8_t AQKeyBufferRead(void) {
    uint8_t c = AQKeyBufferPeek();
    if (readIndex != writeIndex) readIndex = (readIndex + 1) % BUFFER_SIZE;
    return c;
}

uint8_t AQKeyBufferPeek(void) { return (readIndex == writeIndex) ? 0 : buffer[readIndex]; }
void AQKeyBufferClear(void) { readIndex = writeIndex = 0; }

void AQKeyboardSetMode(int newMode) { mode = newMode; }
int AQKeyboardGetMode(void) { return mode; }
