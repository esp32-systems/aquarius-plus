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

bool AQInitialise(const AQROM *roms);                                               // Set up and reset. false : a ROM is missing
void AQRunFrame(bool skipDrawing);                                                  // Run a 60th of a second.
