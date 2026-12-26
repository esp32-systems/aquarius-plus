// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      aquarius_module_local.h
//      Purpose :   The Aquarius+ : the machine's internals.
//      Date :      23rd December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once

#include "aquarius_module.h"

#define CTL_NOPORTS     (0x01)                                                      // SYSCTRL ($FB) : no extended ports
#define CTL_NOSOUND     (0x02)                                                      // No AYs
#define CTL_TURBO       (0x04)                                                      // 7.16MHz,
#define AQ_UNLIMITED    (8)                                                         // How many times 3.58MHz it is
#define SPEED_PARTS     (64)
#define CTL_UNLIMITED   (0x08)                                                      // and with this too 28.6MHz
#define CTL_WARM        (0x80)                                                      // Read : the last reset was a warm one ;
#define CTL_RESET       (0x80)                                                      // write : reset.

void AQKeyboardReset(void);
uint8_t AQKeyboardRead(uint8_t rows);                                               // $FF : rows is A8-A15, 0 to read one
uint8_t AQKeyBufferRead(void);                                                      // $FA
uint8_t AQKeyBufferPeek(void);
void AQKeyBufferClear(void);

void AQAdjustUnlimited(int taken,int available);                                    // Unlimited turbo, to fit the time
void AQResetUnlimited(void);

void AQSoundReset(void);
void AQSoundWrite(int chip,bool number,uint8_t data);                               // $F6-$F9
uint8_t AQSoundRead(int chip);
void AQSoundDAC(uint8_t data);                                                      // $EC
void AQSoundBeeper(bool on);                                                        // $FC
void AQSoundAdvance(int cycles);                                                    // The time, in T-states at 3.58MHz
bool AQSoundIsBusy(void);

int AQTapeRead(void);                                                               // $FC
void AQTapeWrite(bool level);
void AQTapeUpdate(void);
bool AQTapeIsFast(void);                                                            // It is being read, flat out

void AQCountCycles(int cycles);
void AQKeyboardInitialise(void);
void AQKeyboardUpdate(void);
void AQInputUpdate(void);
bool AQControllerKey(uint8_t code,bool isDown);                                      // true if it was the controller's
