// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      main.c
//      Purpose :   The Aquarius+.
//      Date :      23rd December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#include "aqplus.h"
#include <string.h>
#include <stdlib.h>

extern const AQROM aquariusROMs[];                                                  // aquarius_roms.c, made from the ROMs.

/**
 * @brief      Run the Aquarius+.
 *
 * @return     Never returns on the board.
 */
int MAINPROGRAM(void) {
    DSPInitialise();
    HIDInitialise();
    SNDInitialise();
    STGInitialise();
    if (!AQInitialise(aquariusROMs)) return 1;
    LOG("Aquarius+ started");
    while (COMAppRunning()) {
        AQRunFrame(false);
        COMUpdate();
    }
    return 0;
}
