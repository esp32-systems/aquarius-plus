// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      aqvideo_module.h
//      Purpose :   The Aquarius+'s video : text, tiles, bitmaps and sprites, interface.
//      Date :      23rd December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      The machine calls AQVStartLine() at the start of each line, which counts lines and sets
//      the interrupts, and AQVDrawLine() at the end of it, which draws it on the display. On
//      the board core 1 does the drawing, from a copy of the registers (aqvideo_output.c).
//
//      See documents/development/hardware.md for the hardware, documents/components/aqvideo.md for this.
//

#pragma once

#include <stdint.h>
#include <stdbool.h>

#include "common_module.h"

#define AQV_LINES           (263)                                                   // Lines a frame, the last half a line
#define AQV_VISIBLE         (240)                                                   // Those seen, borders included
#define AQV_VRAM_SIZE       (0x4000)
#define AQV_CHRAM_SIZE      (0x800)

#define AQV_TEXT            (0x01)                                                  // VCTRL ($E0)
#define AQV_GRAPHICS        (0x06)
#define AQV_SPRITES         (0x08)
#define AQV_TEXT_FRONT      (0x10)
#define AQV_REMAP_BORDER    (0x20)
#define AQV_80_COLUMNS      (0x40)
#define AQV_PAGE            (0x80)

void AQVInitialise(void);
void AQVReset(bool cold);                                                           // cold : the memory and palette as well

uint8_t AQVReadPort(int port);                                                      // $E0-$EF (port is 0-15)
void AQVWritePort(int port,uint8_t data);
uint8_t AQVGetControl(void);                                                        // VCTRL, with no side effects
int AQVGetLine(void);                                                               // The line now, 0-262
bool AQVInPicture(void);                                                            // On lines 16-215 ($FD)
bool AQVIRQ(void);                                                                  // The state of the interrupt

const uint8_t *AQVMemory(void);                                                     // The video RAM, 16K
const uint8_t *AQVCharacterMemory(void);                                            // The character RAM, 2K
const uint8_t *AQVTextWindow(int half);                                             // 1K of text RAM : $3000 (0), $3400 (1)
void AQVWriteMemory(const uint8_t *where,uint8_t data);                             // Write in one of those.

void AQVStartLine(int line);
void AQVDrawLine(void);
void AQVSetWide(bool wide);                                                         // The 704 x 480 timing, not 640 x 480
bool AQVIsWide(void);
void AQVRedrawAll(void);                                                            // Something else drew on the display.

typedef struct {
    uint64_t cycles;                                                                // The processor's, all the lines together
    uint64_t making;                                                                // Of those, making the line ; the rest is the display
    uint32_t lines,slowest;                                                         // How many lines ; the most cycles one took
    uint32_t cyclesPerUs;                                                           // 0 on the PC : not measured
} AQVLINETIMES;

void AQVGetLineTimes(AQVLINETIMES *t);                                              // Since the last call
void AQVWaitForLines(void);                                                         // Until all those queued are on the display
void AQVGetText(uint8_t *text,uint8_t *colours,int *columns,int *rows);             // The text screen, as it is shown
