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
//          -wav <file>         Record the sound, and don't play it
//          -type <text>        Type text, once something wants keys (\n is RETURN)
//          -run <file>         Type RETURN, to leave the first screen, then RUN "<file>"
//          -load <file>        The same
//          -dump <file>        Save memory, all 64K as the Z80 sees it, then the 512K of RAM, when it closes
//          -test <file>        Run a test program (a file on the PC) instead of the ROMs, with
//                              ports $D0 (print) and $D1 (exit)
//

#include "aqplus.h"
#include "input.h"
#include "menu.h"
#include <string.h>
#include <stdlib.h>
#ifdef CPU_DEBUGGER
#include "z80_debugger.h"
#endif

#define WAV_FRAME       (1024)                                                      // Room for a frame's pairs of samples

#define ROMS            (7)

static ROMFILE romFiles[ROMS + 1] = {
    { "fpgarom.bin",256 },{ "boot.bin",739 },{ "default.chr",2048 },{ "latin1b.chr",2048 },
    { "sysrom.bin",65536 },{ "sysrom_s2.bin",8192 },{ "ptplay.bin",1792 },{ NULL }
};
static const uint16_t dates[ROMS][2] = {                                            // The date and time of each, on the real one
    { 0x21,0 },{ 0x5D2C,0x79ED },{ 0x5956,0x732E },{ 0x5A98,0x6AA0 },{ 0x5CFE,0x4390 },{ 0x5956,0x732E },{ 0x5958,0x72E2 }
};
static AQROM aquariusROMs[ROMS + 1];                                                // The same, for the machine

static uint32_t framesWanted = 0;                                                   // -frames, 0 for no limit
static const char *testFile = NULL;
static FILE *wavFile = NULL;                                                        // -wav
static const char *pictureFile = NULL,*dumpFile = NULL;                             // -screenshot, -dump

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
        if (strcmp(option,"-wav") == 0) wavFile = fopen(value,"wb");
        if (strcmp(option,"-type") == 0) _Type(value);
        if (strcmp(option,"-run") == 0 || strcmp(option,"-load") == 0) { _Type("\\nRUN \"");_Type(value);_Type("\"\\n"); }
        if (strcmp(option,"-tape") == 0) { const char *why = AQLoadTape(value);if (why != NULL) LOG("%s : %s",value,why); }
        if (strcmp(option,"-test") == 0) testFile = value;
        if (strcmp(option,"-dump") == 0) dumpFile = value;
    }
}

#define PROGRAM_SIZE    (0x10000)                                                   // The most of -test's

/**
 * @brief      Run -test's program.
 *
 * @return     false if it can't be.
 */
static bool _StartTest(void) {
    uint8_t *program = malloc(PROGRAM_SIZE);                                        // (Not static : internal RAM is short.)
    FILE *f = fopen(testFile,"rb");
    int size = (f == NULL || program == NULL) ? -1 : (int)fread(program,1,PROGRAM_SIZE,f);
    if (f != NULL) fclose(f);
    if (size >= 0) AQStartTest(program,size);
    free(program);
    return size >= 0;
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

#define FIRST_RAM_PAGE  (32)
#define PAGES           (64)

/**
 * @brief      Save memory, for -dump.
 *
 * @return     false if it can't be.
 */
static bool _SaveMemory(void) {
    FILE *f = fopen(dumpFile,"wb");
    if (f == NULL) { LOG("Can't write %s",dumpFile);return false; }
    for (int a = 0;a < 0x10000;a++) fputc(AQReadMemory(a),f);
    for (int p = FIRST_RAM_PAGE;p < PAGES;p++) for (int a = 0;a < AQ_PAGE_SIZE;a++) fputc(AQReadPage(p,a),f);
    return fclose(f) == 0;
}

/**
 * @brief      -wav : make the sound of the frames run since last time, and add it to the file.
 *             The sound output isn't used, so it is right whatever the speed is.
 *
 * @param[in]  end  The end : fill in the header
 */
static void _WriteWav(bool end) {
    static uint32_t bytes = 0,lastFrame = 0;
    static uint64_t part = 0;                                                       // Of a sample, left over (800.8 a frame)
    static int16_t samples[WAV_FRAME * 2];
    uint32_t header[11] = { 0x46464952,36 + bytes,0x45564157,0x20746D66,16,0x00020001,
                            SNDGetSampleFrequency(),SNDGetSampleFrequency() * 4,0x00100004,0x61746164,bytes };
    if (bytes == 0 || end) { rewind(wavFile);fwrite(header,1,sizeof(header),wavFile); }
    for (;lastFrame < AQGetFrameCount() && !end;lastFrame++) {
        const uint64_t second = 1000000ULL * AQ_FRAME_DIVISOR;
        part += (uint64_t)SNDGetSampleFrequency() * AQ_FRAME_NUMERATOR;
        int count = part / second;
        part -= count * second;
        AQSoundRender(samples,count);
        bytes += fwrite(samples,1,count * 4,wavFile);
    }
    if (end) fclose(wavFile);
}

/**
 * @brief      Load the ROMs.
 *
 * @return     false if they can't be.
 */
static bool _LoadROMs(void) {
    CTLSetWaiting(true);
    if (!ROMLoad("aquarius-plus",romFiles,CTLUpdate)) return false;
    CTLSetWaiting(false);
    for (int i = 0;i < ROMS;i++) {
        const AQROM rom = { romFiles[i].name,romFiles[i].data,romFiles[i].size,dates[i][0],dates[i][1] };
        aquariusROMs[i] = rom;
    }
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
    if (!_LoadROMs()) return 1;
    static const CTLMENU menu = { MEN_ROWS,MEN_COLUMNS,MENIsOpen,MENGetSelected,MENGetText };
    CTLSetMenu(&menu);INPInitialise();
    SETLoad();
    NETInitialise();
    _Options();
    if (!AQInitialise(aquariusROMs)) return 1;
    if (testFile != NULL && !_StartTest()) { LOG("Can't run %s",testFile);return 1; }
    if (wavFile == NULL) SNDSetSource(AQSoundRender);
    #ifdef CPU_DEBUGGER
    DBGSetIdle(CTLUpdate);                                                          // Commands work in the debugger too.
    #endif
    LOG("Aquarius+ started");
    while (COMAppRunning()) {
        CTLUpdate();                                                                // Commands from the PC
        if (MENUpdate()) { COMUpdate();continue; }                                  // It is open : the Aquarius+ is stopped
        INPUpdate();
        bool frame = AQUpdate();
        if (frame && wavFile != NULL) _WriteWav(false);
        if (frame && framesWanted != 0 && AQGetFrameCount() >= framesWanted) break;
        COMUpdate();
    }
    if (wavFile != NULL) _WriteWav(true);
    if (pictureFile != NULL && !_SavePicture()) return 1;
    if (dumpFile != NULL && !_SaveMemory()) return 1;
    return 0;
}
