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
//
//      Runs the Aquarius+ in real time, 59.94 frames a second. Scroll Lock stops it, in the
//      debugger (the runtime's -debug starts it stopped).
//
//      In the runtime, these options can be given too (help.txt) :
//
//          -speed <n>          Run at n times the speed, 1-16 ; 0 is flat out
//          -frames <n>         Run for n frames, then close
//          -test <file>        Run a test program (a file on the PC) instead of the ROMs, with
//                              ports $D0 (print) and $D1 (exit)
//

#include "aqplus.h"
#include <string.h>
#include <stdlib.h>

extern const AQROM aquariusROMs[];                                                  // aquarius_roms.c, made from the ROMs.

static int speed = 1;                                                               // 0 is flat out
static uint32_t framesWanted = 0;                                                   // -frames, 0 for no limit
static const char *testFile = NULL;

/**
 * @brief      Read the command line (the runtime's ; the board has none).
 */
static void _Options(void) {
    for (int i = 0;i < COMArgumentCount();i++) {
        char *option = COMArgument(i),*value = COMArgument(i + 1);
        if (value == NULL) continue;
        if (strcmp(option,"-speed") == 0) speed = atoi(value);
        if (strcmp(option,"-frames") == 0) framesWanted = atoi(value);
        if (strcmp(option,"-test") == 0) testFile = value;
    }
}

/**
 * @brief      Run -test's program.
 *
 * @return     false if it can't be.
 */
static bool _StartTest(void) {
    static uint8_t program[0x10000];
    FILE *f = fopen(testFile,"rb");
    if (f == NULL) return false;
    int size = fread(program,1,sizeof(program),f);
    fclose(f);
    AQStartTest(program,size);
    return true;
}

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
    _Options();
    if (!AQInitialise(aquariusROMs)) return 1;
    if (testFile != NULL && !_StartTest()) { LOG("Can't run %s",testFile);return 1; }
    LOG("Aquarius+ started");
    uint64_t start = COMClockMicroseconds(),frames = 0;                             // Frame n is due at start + n x 1001/60 ms.
    uint64_t lastDrawn = 0;
    while (COMAppRunning()) {
        uint64_t now = COMClockMicroseconds();
        uint64_t due = start + frames * AQ_FRAME_NUMERATOR / (AQ_FRAME_DIVISOR * (speed == 0 ? 1 : speed));
        if (speed == 0 || now >= due) {
            uint64_t late = (speed == 0) ? 0 : now - due;
            if (late > 200000) { start = now;frames = 0;late = 0; }                 // Too far behind : start again from here.
            bool draw = late < AQ_FRAME_NUMERATOR / AQ_FRAME_DIVISOR;               // A frame behind : don't draw this one.
            if (speed != 1) draw = now - lastDrawn >= 16000;                        // Faster : only those that will be seen.
            if (draw) lastDrawn = now;
            AQRunFrame(draw);
            frames++;
            if (framesWanted != 0 && AQGetFrameCount() >= framesWanted) break;
        }
        COMUpdate();
    }
    return 0;
}
