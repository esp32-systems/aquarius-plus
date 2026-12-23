// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      aquarius_module.h
//      Purpose :   The Aquarius+ : the machine, interface.
//      Date :      23rd December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once

#include <stdint.h>
#include <stdbool.h>

#include "common_module.h"

typedef struct _AQROM {                                                             // A ROM built in (mkroms.py)
    const char *name;                                                               // NULL ends the list
    const uint8_t *data;
    uint32_t size;
} AQROM;

#define AQ_PAGE_SIZE        (0x4000)
#define AQ_CLOCK            (3579545)                                               // The Z80's, at normal speed
#define AQ_FRAME_NUMERATOR  (1001000)                                               // A frame is 1001/60 ms : in microseconds,
#define AQ_FRAME_DIVISOR    (60)                                                    // this over this.

bool AQInitialise(const AQROM *roms);                                               // Set up and reset. false : a ROM is missing
void AQReset(bool cold);                                                            // cold : as if turned off and on
void AQRunFrame(bool draw);                                                         // Run a 60th of a second.
uint32_t AQGetFrameCount(void);

uint8_t AQReadMemory(uint16_t address);                                             // Memory, as the Z80 sees it now
void AQWriteMemory(uint16_t address,uint8_t data);
uint8_t AQReadPage(int page,uint16_t offset);                                       // A page's memory (0-63), with no overlay
void AQWritePage(int page,uint16_t offset,uint8_t data);
uint8_t AQPeekPort(int port);                                                       // A port, with no side effects
void AQWritePort(int port,uint8_t data);
void AQSetCartridge(const uint8_t *data,int size);                                  // 8K, 16K or more ; NULL for none

void AQStartTest(const uint8_t *data,int size);                                     // Run a test program, not the ROMs.
int AQGetSpeed(void);                                                               // The Z80 is this many times 3.58MHz.
