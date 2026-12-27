// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      aquarius_machine.c
//      Purpose :   The Aquarius+ : memory, ports, and running a frame.
//      Date :      23rd December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Memory is four banks of 16K. What the Z80 sees is kept as a table of 64 pointers, one
//      for each 1K, for reading, and another for writing. They are only worked out again when
//      a bank register changes, or the text RAM's page does, so an access is one lookup.
//
//      A frame is 263 lines (the last one half as long) of 227.5 T-states at normal speed.
//      Each line the Z80 runs for its time, then the line is drawn. See documents/development/hardware.md.
//

#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include "aquarius_module_local.h"
#include "esp32_module.h"
#include "aqvideo_module.h"
#include "z80_module.h"
#ifdef CPU_DEBUGGER
#include "z80_debugger.h"
#endif

#define RAM_PAGE        (32)                                                        // Pages 32-63 are the RAM,
#define RAM_SIZE        (32 * AQ_PAGE_SIZE)
#define PLUSBASIC_PAGE  (60)                                                        // Where its first 16K is loaded, and in it
#define SKIP_ADDRESS    (0x23D2)                                                    // what goes to the first screen
#define SKIP_FRAMES     (600)                                                       // The longest it can take to start
#define CART_PAGE       (16)                                                        // 16-19 the cartridge port,
#define CART_SIZE       (4 * AQ_PAGE_SIZE)
#define VIDEO_PAGE      (20)                                                        // the video RAM,
#define CHARACTER_PAGE  (21)                                                        // the character RAM,
#define BOOT_PAGES      (4)                                                         // and 0-3 the boot ROM.
#define BUSY_PARTS      (8)                                                         // Parts of a line, when samples are played
#define BLOCK           (1024)                                                      // The tables' pointers are to 1K.

static uint8_t *ram = NULL;                                                         // 512K (in PSRAM, on the board)
static uint8_t *cartridge = NULL;                                                   // 64K, or NULL for none
static const AQROM *boot = NULL;                                                    // The boot ROM, and
static uint8_t bootROM[BLOCK];                                                      // Its 256 bytes, 4 times
static uint8_t nothing[BLOCK];                                                      // $FF : no memory there
static uint8_t unwanted[BLOCK];                                                     // Where writes to ROM go

//
//      The tables. A pointer is to where address 0 would be, so the whole address is added to
//      it, not just the low 10 bits. A NULL in the write table is a write to memory that is shown
//      (_WriteVideo()).
//
static const uint8_t *readBlocks[64];
static uint8_t *writeBlocks[64];

static uint8_t banks[4];                                                            // $F0-$F3
static uint8_t systemControl;                                                       // $FB
static int unlimited = AQ_UNLIMITED * SPEED_PARTS;                                  // Unlimited turbo now, in 64ths of 3.58MHz
static int unlimitedCycles = 0;                                                     // Parts of a T-state left over
static bool alwaysTurbo = false;                                                    // The menu's : never slower than 7.16MHz
static bool warmStart;
static bool cassetteOut,printerOut,cpmBit;                                          // $FC, $FE, $FD : what was written
static bool skipStart = true;                                                       // The menu's : no first screen
static int skipping = 0;                                                            // Frames left to look for it
static bool resetWanted = false;                                                    // $FB bit 7 was written.
static bool testing = false;                                                        // A test program : port $D0 prints a
                                                                                    // character, $D1 ends with an exit code.
#define TEST_OUTPUT     (4096)
static bool testKept = false;                                                       // control.py wants its output :
static char testOutput[TEST_OUTPUT];                                                // what it has printed,
static int testLength = 0,testExit = -1;                                            // and its exit code, once it has ended.

static uint32_t frameCount = 0;
static int cyclesOver = 0;                                                          // T-states run past a line's end
static int partCycles = 0;                                                          // 32nds of a T-state, carried

// *******************************************************************************************
//
//                                          Memory
//
// *******************************************************************************************

/**
 * @brief      Where a page's memory is.
 *
 * @param[in]  page    0-63
 * @param[in]  offset  0-$3FFF, a multiple of BLOCK
 * @param      write   Set to where writes go : NULL for the video's, which aren't just written
 *
 * @return     Where reads come from
 */
static const uint8_t *_Page(int page,int offset,uint8_t **write) {
    uint8_t *memory = NULL;
    if (page >= RAM_PAGE) memory = ram + (page - RAM_PAGE) * AQ_PAGE_SIZE + offset;
    *write = NULL;
    if (page == VIDEO_PAGE) return AQVMemory() + offset;
    if (page == CHARACTER_PAGE) return AQVCharacterMemory() + (offset & (AQV_CHRAM_SIZE - 1));
    if (memory != NULL) { *write = memory;return memory; }
    *write = unwanted;                                                              // The rest can't be written.
    if (page < BOOT_PAGES) return bootROM;
    if (page >= CART_PAGE && page < VIDEO_PAGE && cartridge != NULL)
        return cartridge + (page - CART_PAGE) * AQ_PAGE_SIZE + offset;
    return nothing;
}

/**
 * @brief      Work out what the Z80 sees in a bank.
 */
static void KEEPINRAM(_SetBank)(int bank) {
    int page = banks[bank] & 0x3F;
    bool overlay = (banks[bank] & 0x40) != 0,readOnly = (banks[bank] & 0x80) != 0;
    for (int i = 0;i < 16;i++) {
        uint8_t *write;
        const uint8_t *read = _Page(page,i * BLOCK,&write);
        if (page >= RAM_PAGE && readOnly && !(overlay && i >= 14)) write = unwanted; // Read only is only for RAM, and not
        if (overlay && (i == 12 || i == 13)) {                                      // for $3800-$3FFF with overlay.
            const uint8_t *text = AQVTextWindow(i - 12);                            // $3000-$37FF, the text RAM
            if (page != VIDEO_PAGE && page != CHARACTER_PAGE) read = text;          // (With those the page is read, and
            write = NULL;                                                           // writes go to both.)
        }
        int n = bank * 16 + i,base = n * BLOCK;
        readBlocks[n] = read - base;
        writeBlocks[n] = (write == NULL) ? NULL : write - base;
    }
}

static void _SetAllBanks(void) {
    for (int i = 0;i < 4;i++) _SetBank(i);
}

//
//      The pointer for an address's block. Done in 32 bits, as with 16 the compiler makes sure of them
//      again half way, which is two instructions more on the board for every byte read.
//
#define BLOCKOF(table,address) \
    (*(__typeof__(&(table)[0]))((uintptr_t)(table) + (((uint32_t)(address) >> 10) * sizeof(uint8_t *))))

static inline __attribute__((always_inline)) uint8_t _Read(uint16_t address) {
    uint32_t a = address;
    return BLOCKOF(readBlocks,a)[a];
}

/**
 * @brief      A write to the text, video or character RAM. The lines before it are drawn first,
 *             as on the board that is done a little later, by core 1.
 */
static void KEEPINRAM(_WriteVideo)(uint16_t address,uint8_t data) {
    int offset = address & (AQ_PAGE_SIZE - 1),page = banks[address >> 14] & 0x3F;
    if ((banks[address >> 14] & 0x40) && offset >= 0x3000 && offset < 0x3800)       // The text RAM, and what is under it
        AQVWriteMemory(AQVTextWindow((offset - 0x3000) / BLOCK) + offset % BLOCK,data); // (but RAM isn't written).
    if (page == VIDEO_PAGE) AQVWriteMemory(AQVMemory() + offset,data);
    if (page == CHARACTER_PAGE) AQVWriteMemory(AQVCharacterMemory() + (offset & (AQV_CHRAM_SIZE - 1)),data);
}

static inline __attribute__((always_inline)) void _Write(uint16_t address,uint8_t data) {
    uint32_t a = address;
    uint8_t *block = BLOCKOF(writeBlocks,a);
    if (__builtin_expect(block != NULL,1)) block[a] = data; else _WriteVideo(address,data);
}

uint8_t AQReadMemory(uint16_t address) { return _Read(address); }
void AQWriteMemory(uint16_t address,uint8_t data) { _Write(address,data); }

uint8_t AQReadPage(int page,uint16_t offset) {
    uint8_t *write;
    offset &= AQ_PAGE_SIZE - 1;
    return _Page(page & 0x3F,offset & ~(BLOCK - 1),&write)[offset % BLOCK];
}

void AQWritePage(int page,uint16_t offset,uint8_t data) {
    uint8_t *write;
    offset &= AQ_PAGE_SIZE - 1;
    const uint8_t *read = _Page(page & 0x3F,offset & ~(BLOCK - 1),&write);
    if (write != NULL) write[offset % BLOCK] = data; else AQVWriteMemory(read + offset % BLOCK,data);
}

/**
 * @brief      Put a cartridge in, or take it out. Reset to use it.
 *
 * @param[in]  data  It, or NULL. An 8K one is at the end of its 16K, as it is on the real one.
 * @param[in]  size  Up to 64K. The last 16K is page 19, where the boot code looks.
 */
void AQSetCartridge(const uint8_t *data,int size) {
    if (cartridge == NULL && data != NULL) cartridge = malloc(CART_SIZE);
    if (cartridge != NULL) {
        memset(cartridge,0xFF,CART_SIZE);
        if (data == NULL) { free(cartridge);cartridge = NULL; }
        else {
            if (size > CART_SIZE) size = CART_SIZE;
            memcpy(cartridge + CART_SIZE - size,data,size);
        }
    }
    _SetAllBanks();
}

// *******************************************************************************************
//
//                                          Ports
//
// *******************************************************************************************

/**
 * @brief      Read a port. Only the low 8 bits of the address choose it, but the high 8 are the
 *             keyboard's rows.
 */
static uint8_t _In(uint16_t address) {
    int port = address & 0xFF;
    if (port < 0xE0) return 0xFF;                                                   // Nothing below $E0
    if ((systemControl & CTL_NOPORTS) &&                                            // Not there, as on an Aquarius
        (port < 0xF6 || port == 0xF8 || port == 0xF9)) return 0xFF;
    if (port < 0xF0) {
        return AQVReadPort(port & 15);
    }
    if ((systemControl & CTL_NOSOUND) && port >= 0xF6 && port <= 0xF9) return 0xFF;
    switch (port) {
        case 0xF0: case 0xF1: case 0xF2: case 0xF3:
            return banks[port & 3];
        case 0xF4:                                                                  // The ESP32
            return ESPReadControl();
        case 0xF5:
            return ESPReadData();
        case 0xF6: case 0xF7: case 0xF8: case 0xF9:                                 // The AYs
            return AQSoundRead(port >= 0xF8);
        case 0xFA:                                                                  // The keyboard buffer
            return AQKeyBufferRead();
        case 0xFB:                                                                  // SYSCTRL
            return systemControl | (warmStart ? CTL_WARM : 0);
        case 0xFC:                                                                  // The cassette
            return AQTapeRead();
        case 0xFD:                                                                  // In the picture
            return AQVInPicture() ? 1 : 0;
        case 0xFE:                                                                  // The printer : ready
            return 0x01;
        case 0xFF:                                                                  // The keys
            return AQKeyboardRead(address >> 8);
    }
    return 0xFF;
}

/**
 * @brief      A test program's ports : $D0 prints a character, $D1 ends with an exit code. When
 *             control.py started it, they are kept for it.
 */
static void _TestOut(int port,uint8_t data) {
    if (port == 0xD0) {
        if (!testKept) { fputc(data,stdout);fflush(stdout); }
        else if (testLength < TEST_OUTPUT) testOutput[testLength++] = data;
    }
    if (port == 0xD1) {
        testExit = data;
        #ifdef RUNTIME
        if (!testKept) SYSExit(data);
        #endif
    }
}

/**
 * @brief      Write a port.
 */
static void _Out(uint16_t address,uint8_t data) {
    int port = address & 0xFF;
    if (port < 0xE0) {
        if (testing) _TestOut(port,data);
        return;
    }
    if ((systemControl & CTL_NOPORTS) && (port < 0xF6 || port == 0xF8 || port == 0xF9)) return;
    if (port < 0xF0) {
        bool text = (port == 0xE0 && ((AQVGetControl() ^ data) & (AQV_PAGE | AQV_80_COLUMNS)) != 0);
        AQVWritePort(port & 15,data);
        if (port == 0xEC) AQSoundDAC(data);                                         // ($EC is VLINE to read, the DAC to write.)
        if (text) {                                                                 // The text RAM the Z80 sees has changed.
            for (int i = 0;i < 4;i++) if (banks[i] & 0x40) _SetBank(i);
        }
        if (port >= 0xED) Z80SetIRQ(AQVIRQ());                                      // Its interrupts may have.
        return;
    }
    switch (port) {
        case 0xF0: case 0xF1: case 0xF2: case 0xF3:
            if (banks[port & 3] != data) { banks[port & 3] = data;_SetBank(port & 3); }
            break;
        case 0xF4:                                                                  // The ESP32
            ESPWriteControl(data);break;
        case 0xF5:
            ESPWriteData(data);break;
        case 0xF6: case 0xF7: case 0xF8: case 0xF9:                                 // The AYs
            if (!(systemControl & CTL_NOSOUND)) AQSoundWrite(port >= 0xF8,(port & 1) != 0,data);
            break;
        case 0xFA:
            AQKeyBufferClear();break;
        case 0xFB:
            systemControl = data & 0x0F;
            if (data & CTL_RESET) {                                                 // Reset : not in the middle of an
                resetWanted = true;                                                 // instruction, so wait for it
                z80.stop = true;Z80SetIRQ(false);                                   // (see _RunZ80()).
            }
            break;
        case 0xFC:
            cassetteOut = data & 1;AQSoundBeeper(cassetteOut);AQTapeWrite(cassetteOut);break;
        case 0xFD:                                                                  // (The CP/M bit does nothing, as in
            cpmBit = data & 1;break;                                                // the FPGA.)
        case 0xFE:
            printerOut = data & 1;break;
    }
}

/**
 * @brief      What a port would read, without reading it.
 */
uint8_t AQPeekPort(int port) {
    port &= 0xFF;
    if (port == 0xFC) return 0x01;                                                  // (Reading it moves the tape.)
    if (port == 0xFA) return AQKeyBufferPeek();
    if (port == 0xF5 && !(systemControl & CTL_NOPORTS)) return ESPPeekData();
    return _In(port);
}

uint8_t AQReadPort(int port) { return _In(port); }
void AQWritePort(int port,uint8_t data) { _Out(port & 0xFF,data); }
int AQGetBank(int bank) { return banks[bank & 3]; }

#define Z80_READ(a)         _Read(a)
#define Z80_FETCH(a)        _Read(a)
#define Z80_WRITE(a,d)      _Write(a,d)
#define Z80_IN(p)           _In(p)
#define Z80_OUT(p,d)        _Out(p,d)
#define Z80_M1(a)           _Read(a)
#define Z80_ACKNOWLEDGE()   (0xFF)                                                  // The vector, for IM 2
#define Z80_NEXTREG(r,d)    { }                                                     // (The Next's : there is none here.)
#define Z80_IM()            { }
#define Z80_RETN()          { }
#define Z80_RETI()          { }
//
//      Code is read through the table's pointers.
//
#define Z80_PAGE_SHIFT      (10)
#define Z80_PAGES(p)        (readBlocks[p])
#define Z80_TRAPS           (0)
#include "z80_execute.h"

#ifdef CPU_DEBUGGER
int Z80Execute(int cycles) { return DBGExecute(cycles); }
#else
int Z80Execute(int cycles) { return Z80ExecuteInstructions(cycles); }
#endif

// *******************************************************************************************
//
//                                      Set up, and reset
//
// *******************************************************************************************

#ifdef CPU_DEBUGGER
static void _SkipStart(void);
static void _DebugReset(void) { AQRestart(false); }

//
//      The debugger's lines : the banks, SYSCTRL, the line, VCTRL and the interrupts (those
//      that have happened, and those wanted).
//
static void _DebugInfo(int line,char *buffer) {
    if (line == 0) sprintf(buffer,"BNK\t%02X %02X %02X %02X",banks[0],banks[1],banks[2],banks[3]);
    if (line == 1) sprintf(buffer,"LN\t%d\tIQ\t%X/%X",AQVGetLine(),AQVReadPort(15),AQVReadPort(14));
    if (line == 2) sprintf(buffer,"VC\t%02X",AQVGetControl());                               // The video's control, and the system's
    if (line == 3) sprintf(buffer,"SC\t%X",systemControl);
}
#endif

/**
 * @brief      Set up the machine, and turn it on.
 *
 * @param[in]  roms  All of them
 *
 * @return     false if there is no memory, or the boot ROM is missing.
 */
bool AQInitialise(const AQROM *roms) {
    boot = roms;
    while (boot->name != NULL && strcmp(boot->name,"fpgarom.bin") != 0) boot++;
    if (boot->name == NULL || boot->size != 256) { LOG("No boot ROM");return false; }
    for (int i = 0;i < BLOCK;i++) bootROM[i] = boot->data[i & 255];
    ram = malloc(RAM_SIZE);
    if (ram == NULL) { LOG("No memory for the RAM");return false; }
    memset(nothing,0xFF,sizeof(nothing));
    AQVInitialise();
    AQKeyboardInitialise();
    if (!ESPInitialise(roms)) { LOG("No memory for the ESP32");return false; }
    #ifdef CPU_DEBUGGER
    DBGSetMachine(AQReadMemory,_DebugInfo,_DebugReset);
    DBGSetPages(AQReadPage,64,VIDEO_PAGE);
    #endif
    AQRestart(true);
    return true;
}

/**
 * @brief      Reset.
 *
 * @param[in]  cold  true to do what turning it off and on does ; false for the reset key, or
 *                   $FB bit 7, which leave the memory as it is.
 */
void AQReset(bool cold) {
    if (cold) memset(ram,0,RAM_SIZE);
    AQVReset(cold);
    AQKeyboardReset();
    AQSoundReset();
    memset(banks,0,sizeof(banks));
    systemControl = 0;warmStart = !cold;skipping = 0;
    cassetteOut = printerOut = cpmBit = false;
    resetWanted = false;
    _SetAllBanks();
    Z80Reset();
    Z80SetIRQ(false);
}

/**
 * @brief      Reset, and skip the first screen ("Press RETURN key to start") if that is chosen.
 *             AQReset() alone doesn't skip it.
 */
void AQRestart(bool cold) {
    AQReset(cold);
    if (skipStart && !testing) skipping = SKIP_FRAMES;
}

void AQSetSkipStart(bool skip) { skipStart = skip; }
bool AQGetSkipStart(void) { return skipStart; }

/**
 * @brief      Skip the first screen, by a patch while it starts. Before the screen plusBASIC has
 *             JP Z,$00FD (start BASIC, if there is a file that asks for that) then JP $0089 (the
 *             screen). The second is made JP $00FD, once the ROM has been loaded in page 60, and
 *             put back when it has been used. If they aren't there nothing is changed. This is
 *             called after each line : loading the rest of the ROM takes far longer.
 */
static void _SkipStart(void) {
    static const uint8_t code[5] = { 0xCA,0xFD,0x00,0xC3,0x89 };
    uint8_t now[5];
    for (int i = 0;i < 5;i++) now[i] = AQReadPage(PLUSBASIC_PAGE,SKIP_ADDRESS + i);
    if (memcmp(now,code,4) != 0) return;
    if (now[4] == code[4] && skipping > 1) AQWritePage(PLUSBASIC_PAGE,SKIP_ADDRESS + 4,0xFD);
    bool isPast = (banks[0] & 0x3F) == PLUSBASIC_PAGE && z80.pc >= 0xFD && z80.pc < 0x10F;
    if (now[4] == 0xFD && (isPast || skipping == 1)) {                              // Used, or it never was
        AQWritePage(PLUSBASIC_PAGE,SKIP_ADDRESS + 4,code[4]);
        skipping = 0;
    }
}

/**
 * @brief      Run a test program instead of the ROMs. It is put in RAM, from page 32, and its
 *             first 256 bytes are the boot ROM, so it starts at $0000 as the Z80 does after a
 *             reset : with every bank page 0. It has to choose page 32 itself.
 *
 * @param[in]  data  The program
 * @param[in]  size  Its size, up to 64K
 */
void AQStartTest(const uint8_t *data,int size) {
    testing = true;testKept = false;
    for (int i = 0;i < BLOCK;i++) bootROM[i] = ((i & 255) < size) ? data[i & 255] : 0;
    AQReset(true);
    memcpy(ram,data,size > 0x10000 ? 0x10000 : size);
}

/**
 * @brief      The same, but the program is already in RAM, and what it prints is kept.
 */
void AQStartLoadedTest(void) {
    testing = testKept = true;testLength = 0;testExit = -1;
    for (int i = 0;i < BLOCK;i++) bootROM[i] = ram[i & 255];
    AQReset(false);                                                                 // Turned on, but the RAM is kept.
    AQVReset(true);
    warmStart = false;
}

/**
 * @brief      Go back to the ROMs.
 */
void AQEndTest(void) {
    testing = false;
    for (int i = 0;i < BLOCK;i++) bootROM[i] = boot->data[i & 255];
    AQReset(true);
}

void AQSetTurbo(bool always) { alwaysTurbo = always; }
bool AQGetTurbo(void) { return alwaysTurbo; }

/**
 * @brief      What a loaded test has printed.
 *
 * @param      exitCode  Set to its exit code, -1 if it hasn't ended
 * @param      length    Set to the length
 *
 * @return     The text (no 0 at the end)
 */
const char *AQGetTestOutput(int *exitCode,int *length) {
    *exitCode = testExit;*length = testLength;
    return testOutput;
}

uint32_t AQGetFrameCount(void) { return frameCount; }

int AQGetSpeed(void) {
    if (!(systemControl & CTL_TURBO)) return alwaysTurbo ? 2 : 1;
    return (systemControl & CTL_UNLIMITED) ? AQ_UNLIMITED : 2;
}

/**
 * @brief      Unlimited turbo is 28.6MHz, or as much of it as there is time for : so that there are
 *             still 60 frames a second. Call this after each frame at real speed.
 *
 * @param[in]  taken      How long the frame took, in us
 * @param[in]  available  How long it can take
 */
void KEEPINRAM(AQAdjustUnlimited)(int taken,int available) {
    if (AQGetSpeed() != AQ_UNLIMITED || taken <= 0) return;
    int fits = unlimited * available / taken;
    if (fits > unlimited) fits = unlimited + (fits - unlimited + 7) / 8;            // Slower at once, faster by degrees
    unlimited = (fits < 2 * SPEED_PARTS) ? 2 * SPEED_PARTS : (fits > AQ_UNLIMITED * SPEED_PARTS) ? AQ_UNLIMITED * SPEED_PARTS : fits;
}

/**
 * @brief      Unlimited turbo at its most, whatever the time (if it isn't at real speed).
 */
void AQResetUnlimited(void) { unlimited = AQ_UNLIMITED * SPEED_PARTS; }

// *******************************************************************************************
//
//                                          Running
//
// *******************************************************************************************

/**
 * @brief      Run the Z80 for a time, and do a reset it asked for.
 *
 * @param[in]  cycles  T-states. What it runs over is taken off the next time.
 */
static void KEEPINRAM(_RunZ80)(int cycles) {
    while (cyclesOver < cycles) {
        int done = Z80Execute(cycles - cyclesOver);
        if (resetWanted) AQRestart(false);
        if (done == 0) break;                                                       // (The debugger : closing.)
        cyclesOver += done;
    }
    cyclesOver -= cycles;
    if (cyclesOver < 0) cyclesOver = 0;
}

/**
 * @brief      Run a frame.
 *
 * @param[in]  draw  false not to draw it
 */
void KEEPINRAM(AQRunFrame)(bool draw) {
    #ifdef CPU_DEBUGGER
    DBGNewFrame();
    #endif
    for (int line = 0;line < AQV_LINES;line++) {
        AQVStartLine(line);
        Z80SetIRQ(AQVIRQ() && !resetWanted);
        bool busy = AQSoundIsBusy();                                                // Samples need finer times than a line.
        int parts = busy ? BUSY_PARTS : 1,part32 = (line == AQV_LINES - 1 ? 455 : 910) * (busy ? 8 / BUSY_PARTS : 8);
        for (int part = 0;part < parts;part++) {
            partCycles += part32;                                                   // (In 32nds : the last is half a line.)
            int time = partCycles >> 5;                                             // At 3.58MHz
            partCycles &= 31;
            int speed = AQGetSpeed();                                               // At the speed it is now
            int cycles = time * speed;
            if (speed == AQ_UNLIMITED) {
                unlimitedCycles += time * unlimited;
                cycles = unlimitedCycles / SPEED_PARTS;unlimitedCycles %= SPEED_PARTS;
            }
            _RunZ80(cycles);
            AQCountCycles(cycles);
            AQSoundAdvance(time);
        }
        if (draw) AQVDrawLine();
        if (skipping != 0) _SkipStart();
    }
    if (skipping > 1) skipping--;
    AQTapeUpdate();
    frameCount++;
}
