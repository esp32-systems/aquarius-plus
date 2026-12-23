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
//          -screenshot <file>  Save the display (a PPM file on the PC) when it closes
//          -type <text>        Type text, once something wants keys (\n is RETURN)
//          -run <file>         Type RETURN, to leave the first screen, then RUN "<file>"
//          -test <file>        Run a test program (a file on the PC) instead of the ROMs, with
//                              ports $D0 (print) and $D1 (exit)
//

#include "aqplus.h"
#include <string.h>
#include <stdlib.h>
#ifdef CPU_DEBUGGER
#include "z80_debugger.h"
#endif

extern const AQROM aquariusROMs[];                                                  // aquarius_roms.c, made from the ROMs.

static uint32_t framesWanted = 0;                                                   // -frames, 0 for no limit
static const char *testFile = NULL;
static const char *pictureFile = NULL;                                              // -screenshot

/**
 * @brief      Type some text, for -type and -run. \n in it is RETURN.
 */
static void _Type(const char *text) {
    for (;*text != '\0';text++) {
        uint8_t c = *text;
        if ((text[0] == '\\' && text[1] == 'n')) { c = '\r';text++; }
        AQType(&c,1);
    }
}

/**
 * @brief      Read the command line (the runtime's ; the board has none).
 */
static void _Options(void) {
    for (int i = 0;i < COMArgumentCount();i++) {
        char *option = COMArgument(i),*value = COMArgument(i + 1);
        if (value == NULL) continue;
        if (strcmp(option,"-speed") == 0) AQSetSpeed(atoi(value));
        if (strcmp(option,"-frames") == 0) framesWanted = atoi(value);
        if (strcmp(option,"-screenshot") == 0) pictureFile = value;
        if (strcmp(option,"-type") == 0) _Type(value);
        if (strcmp(option,"-run") == 0) { _Type("\\nRUN \"");_Type(value);_Type("\"\\n"); }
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
 * @brief      Save the display, for -screenshot : a PPM file, red, green and blue bytes (the
 *             frame buffer is blue, green, red).
 *
 * @return     false if it can't be.
 */
static bool _SavePicture(void) {
    FILE *f = fopen(pictureFile,"wb");
    if (f == NULL) { LOG("Can't write %s",pictureFile);return false; }
    AQDrawNextFrame();                                                              // (It may not have been drawn.)
    AQRunFrame(true);
    fprintf(f,"P6\n%d %d\n255\n",DSP_WIDTH,DSP_HEIGHT);
    const uint8_t *p = DSPGetFrameBuffer();
    for (int i = 0;i < DSP_WIDTH * DSP_HEIGHT;i++,p += 3) { fputc(p[2],f);fputc(p[1],f);fputc(p[0],f); }
    return fclose(f) == 0;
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
    SNDSetSource(AQSoundRender);
    #ifdef CPU_DEBUGGER
    DBGSetIdle(CTLUpdate);                                                          // Commands work in the debugger too.
    #endif
    LOG("Aquarius+ started");
    while (COMAppRunning()) {
        CTLUpdate();                                                                // Commands from the PC
        if (AQUpdate() && framesWanted != 0 && AQGetFrameCount() >= framesWanted) break;
        COMUpdate();
    }
    if (pictureFile != NULL && !_SavePicture()) return 1;
    return 0;
}
