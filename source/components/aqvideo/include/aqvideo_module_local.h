// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      aqvideo_module_local.h
//      Purpose :   The Aquarius+'s video : its internals.
//      Date :      23rd December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once

#include "aqvideo_module.h"
#include "display_module.h"

#define PICTURE_TOP     (16)                                                        // The picture is lines 16-215,
#define PICTURE_LINES   (200)
#define PICTURE_WIDTH   (640)                                                       // 640 pixels across, and in the 704 x 480
#define BORDER_WIDTH    (32)                                                        // timing has a border each side.
#define LINE_WIDTH      (PICTURE_WIDTH + BORDER_WIDTH * 2)

typedef struct {
    uint16_t x;                                                                     // 0-511
    uint8_t y;
    uint8_t index;                                                                  // The tile, bits 0-7
    uint8_t attributes;                                                             // SPR_ bits
} AQVSPRITE;

#define SPR_ENABLE      (0x80)
#define SPR_PRIORITY    (0x40)
#define SPR_PALETTE(a)  (((a) >> 4) & 3)
#define SPR_16HIGH      (0x08)
#define SPR_VFLIP       (0x04)
#define SPR_HFLIP       (0x02)
#define SPR_INDEX8      (0x01)

//
//      What drawing a line needs, apart from the memory. It is all in one structure so that on
//      the board it can be copied, for core 1 to draw from while the Z80 goes on.
//
typedef struct {
    uint8_t control;                                                                // VCTRL
    bool columns80;                                                                 // As it was in the vertical blank
    bool wide;                                                                      // The 704 x 480 timing
    uint16_t scrollX;
    uint8_t scrollY;
    uint16_t palette[64];                                                           // $RGB
    uint32_t colours[64];                                                           // The same, $00RRGGBB
    AQVSPRITE sprites[64];
} AQVSTATE;

extern uint8_t aqvRAM[AQV_VRAM_SIZE];
extern uint8_t aqvCharacters[AQV_CHRAM_SIZE];
extern uint8_t aqvText[2048],aqvTextColours[2048];                                  // The text RAM is 2048 pairs.

//
//      Everything is two pixels wide, unless there is 80 column text.
//
static inline bool AQVIsDouble(const AQVSTATE *s) {
    return !(s->columns80 && (s->control & AQV_TEXT));
}

int AQVRenderLine(const AQVSTATE *s,int line,uint8_t *out);                         // To palette entries, returns the width
void AQVOutputInitialise(void);
void AQVOutputLine(const AQVSTATE *s,bool changed,int line);                        // Draw it, and put it on the display.
