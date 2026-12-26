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

typedef struct _AQROM {                                                             // A ROM, or a file of esp:
    const char *name;                                                               // NULL ends the list
    const uint8_t *data;
    uint32_t size;
    uint16_t date,time;                                                             // As FAT has them, for esp:
} AQROM;

#define AQ_PAGE_SIZE        (0x4000)
#define AQ_CLOCK            (3579545)                                               // The Z80's, at normal speed
#define AQ_FRAME_NUMERATOR  (1001000)                                               // A frame is 1001/60 ms : in microseconds,
#define AQ_FRAME_DIVISOR    (60)                                                    // this over this.

bool AQInitialise(const AQROM *roms);                                               // Set up and reset. false : a ROM is missing
void AQReset(bool cold);                                                            // cold : as if turned off and on
void AQRestart(bool cold);                                                          // The same, past the first screen if chosen
void AQSetSkipStart(bool skip);                                                     // (To start with it is.)
bool AQGetSkipStart(void);
void AQRunFrame(bool draw);                                                         // Run a 60th of a second.
uint32_t AQGetFrameCount(void);

uint8_t AQReadMemory(uint16_t address);                                             // Memory, as the Z80 sees it now
void AQWriteMemory(uint16_t address,uint8_t data);
uint8_t AQReadPage(int page,uint16_t offset);                                       // A page's memory (0-63), with no overlay
void AQWritePage(int page,uint16_t offset,uint8_t data);
uint8_t AQPeekPort(int port);                                                       // A port, with no side effects
uint8_t AQReadPort(int port);                                                       // As the Z80 does : 16 bits, for the keys
void AQWritePort(int port,uint8_t data);
int AQGetBank(int bank);                                                            // $F0-$F3
void AQSetCartridge(const uint8_t *data,int size);                                  // 8K, 16K or more ; NULL for none

void AQStartLoadedTest(void);                                                       // The same, already in page 32 (control.py)
void AQEndTest(void);
const char *AQGetTestOutput(int *exitCode,int *length);
void AQStartTest(const uint8_t *data,int size);                                     // Run a test program, not the ROMs.
void AQSetTurbo(bool always);                                                       // 7.16MHz, even if the program doesn't ask
bool AQGetTurbo(void);
int AQGetSpeed(void);                                                               // The Z80 is this many times 3.58MHz.

//
//      Running in real time (aquarius_run.c)
//
#define AQ_MAX_SPEED        (16)

typedef struct _AQSTATISTICS {                                                      // Since it started
    uint64_t cycles;                                                                // T-states run
    uint64_t busy;                                                                  // Microseconds running the machine
    uint32_t frames,drawn;
} AQSTATISTICS;

bool AQUpdate(void);                                                                // Run a frame, if it is time to
void AQSetSpeed(int times);                                                         // Times real speed, 0 for flat out
int AQGetRunSpeed(void);
void AQPause(bool on);
bool AQIsPaused(void);
void AQRunFrames(uint32_t frames);                                                  // Run these, then pause.
uint32_t AQFramesLeft(void);
void AQDrawNextFrame(void);
const AQSTATISTICS *AQGetStatistics(void);

//
//      The keyboard (aquarius_keyboard.c)
//
#define AQKEY_ON            (0x01)                                                  // The keyboard buffer's mode : it is used,
#define AQKEY_ASCII         (0x02)                                                  // it has ASCII codes, not the Aquarius's,
#define AQKEY_REPEAT        (0x04)                                                  // and keys repeat

void AQKeyboardSetMode(int mode);
int AQKeyboardGetMode(void);

//
//      The mouse and gamepads (aquarius_input.c)
//
#define AQ_MOUSE_SPEEDS     (8)                                                     // The divisor can be 1 to this.
#define AQ_MOUSE_DIVISOR    (4)                                                     // To start with
bool AQGetMouse(uint8_t data[5]);                                                   // For GETMOUSE, false if there isn't one
bool AQGetGamepad(int n,uint8_t data[8]);                                           // For GETGAMECTRL, false if there can't be
void AQSetMouseDivisor(int divisor);
int AQGetMouseDivisor(void);
void AQSetKeyboardController(bool on);                                              // Cursor keys and those above are the
bool AQGetKeyboardController(void);                                                 // first hand controller.

//
//      Cartridges (aquarius_cartridge.c)
//
const char *AQLoadCartridge(const char *name);                                      // NULL, or why not. NULL takes it out
const char *AQGetCartridgeName(void);                                               // "" for none

//
//      The cassette (aquarius_tape.c)
//
const char *AQLoadTape(const char *name);                                           // NULL, or why not. NULL takes it out
const char *AQGetTapeName(void);                                                    // "" for none
void AQRewindTape(void);
int AQGetTapePercent(void);                                                         // How far along it is
void AQSetTapeFast(bool fast);                                                      // Run flat out while it is read
bool AQGetTapeFast(void);

//
//      What the application needs. It is given each key first : true if it has used it, and the
//      Aquarius+ shouldn't have it.
//
void AQSetKeyFilter(bool (*filter)(uint8_t usbCode,uint8_t modifiers));
const char *AQBuildCommit(void);                                                    // The git commit it was built from

bool AQType(const uint8_t *text,int length);                                        // false : there is no room
int AQTypingLeft(void);
void AQStopTyping(void);
bool AQKeyBufferAdd(uint8_t c);                                                     // false : it is full

//
//      Sound (aquarius_sound.c), and the hand controllers, which are on its ports
//
void AQSoundRender(int16_t *stereo,int frames);                                     // For SNDSetSource()
void AQSetController(int n,uint8_t data);                                           // 0 bits for what is pressed
void AQHoldController(int n,uint8_t data);                                          // The same, as well (control.py)
