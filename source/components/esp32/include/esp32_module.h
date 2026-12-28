// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      esp32_module.h
//      Purpose :   The Aquarius+'s ESP32 : files, the time, the network and controllers, by messages.
//      Date :      23rd December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once

#include <stdint.h>
#include <stdbool.h>

#include "common_module.h"
#include "aquarius_module.h"

#ifdef RUNTIME
#define ESP_HOME            ""                                                      // The Aquarius's card is the PC's storage directory,
#else
#define ESP_HOME            "/aquarius-plus"                                        // or this directory of the board's SD card.
#endif

bool ESPInitialise(const AQROM *roms);                                                           // false : there is no memory
void ESPReset(void);                                                                // As its RESET command
void ESPWriteControl(uint8_t data);                                                 // Port $F4
uint8_t ESPReadControl(void);
void ESPWaitForReply(void);                                                         // If the network has to answer (control.py)
void ESPWriteData(uint8_t data);                                                    // Port $F5
uint8_t ESPReadData(void);
uint8_t ESPPeekData(void);                                                          // The same, but it isn't taken.
