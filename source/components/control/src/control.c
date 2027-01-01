// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      control.c
//      Purpose :   Control of the Aquarius+ from the PC, over the serial link.
//      Date :      11th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      A program on the PC (source/scripts/control.py) sends commands over the serial
//      link : on the board the USB-C port the log uses, in the runtime a TCP port (-control).
//      They are done by CTLUpdate(), between the Aquarius+'s frames.
//
//      A command is a line of text : a word, then its arguments, separated by spaces. Every
//      number, and every name or data, is in hex (names and data as two digits a byte), so
//      nothing needs quoting. The reply is a line : "OK", perhaps followed by a space and
//      the answer, or "ERR" and a message.
//
//      HELLO                       Start : the log is turned off. OK AQPLUSCONTROL <version>
//      BYE                         End : the log is turned on again (also after 10s silence).
//      STATUS                      OK <paused> <frames left to run> <frame count>
//      DIR <dir>                   OK <entries> : each <D or F>:<size>:<name>, comma separated
//      READ <file> <offset> <n>    OK <data> : up to n bytes (n up to 4096) from offset
//      WRITE <file> <offset> <data>   Write into an existing file (extending it at its end)
//      CREATE <file>               A new empty file (replacing any)
//      DELETE <file>               Delete a file, or an empty directory
//      RENAME <old> <new>
//      MKDIR <dir>
//      REGS                        OK then AF BC DE HL IX IY SP PC AF' BC' DE' HL' I R IM IFF1
//      SETREG <reg> <value>        AF BC DE HL IX IY SP PC, or A F B C D E H L I R
//      PEEK <address> <n>          OK <data> : up to 4096 bytes, as the Z80 sees them now
//      POKE <address> <data>
//      PAGEREAD <page> <offset> <n>      The same, from a page (0-3F), whatever the banks are
//      PAGEWRITE <page> <offset> <data>
//      PORTS                       OK <data> : what $E0-$FF read, with no side effects
//      IN <port> [n]               OK <data> : read a port, n times, as the Z80 does (16 bits)
//      OUT <port> <value>          Write a port
//      ESP32 <data>                OK <data> : a message to the ESP32, and its reply
//      RESET <cold> [skip]         0 the reset key, 1 off and on ; 1 to skip the first screen, if
//                                  that is chosen (without it, it is always shown)
//      PAUSE, RESUME               Stop and start the Aquarius+
//      RUN <frames>                Run that many frames, then pause
//      SPEED [n] [turbo]           OK <n> : times real speed, 0 flat out. <turbo> 1 for 7.16MHz at least
//      JOY <n> <value>             What is on hand controller 0 or 1 (0 bits pressed), until it is
//                                  FF
//      KEYS <modifiers> [codes]    Hold these USB keys (hex pairs, 6 at most), until the next KEYS
//      TEST <n>                    1 start the test program in page 32, 2 how is it doing, 0 go back
//                                  to the ROMs : OK <exit code, - if running> <what it printed>
//      CARTRIDGE [file]            Put it in, or with no file take it out. RESET 1 to use it
//      NETWORK [<in>]              OK <state> <address> : 0 off, 1 broken, 2 no cable, 3 no address,
//                                  4 ready. <in> 0 pretends that the cable is out, 1 in
//      MENU                        OK, and if the menu is open the row chosen and its text, 36 x 18
//      REPORT <type> <id> <data>   Pretend that a USB device sent this : D (its descriptor), G
//                                  (a pad), U (unplugged) or M (mouse). id is its VID and PID
//      KEYSJOY <0 or 1>            The keyboard is the first hand controller
//      TYPE [data]                 OK <n> : type these characters ; n are waiting to be
//      SCREEN                      OK <columns> <rows> <data> : the text screen's characters
//      STATS                       OK <us> <T-states> <us busy> <frames> <drawn> <free memory>
//      SOUND                       OK <data> : the last 10ms played, 16 bit samples, left, right
//      LINETIMES                   OK <cycles> <lines> <slowest> <cycles per us> <making> :
//                                  drawing (making is part of cycles), since the last LINETIMES (the board)
//      TASKS                       OK <name>:<core>:<us>, ... since the last TASKS (the board)
//      LINE <y>                    OK <count><colour>... : a line of the display (720), count 3
//                                  digits, colour 6 (red, green, blue) ; or = as the one above
//

#include <string.h>
#include <ctype.h>
#include "control_module.h"
#include "aquarius_module.h"
#include "esp32_module.h"
#include "network_module.h"
#include "keyboard_module.h"
#include "aqvideo_module.h"
#include "sound_module.h"
#include "z80_module.h"
#include "storage_module.h"
#include "display_module.h"

#define VERSION         (1)
#define MAX_REPORT      (512)                                                       // and a USB report
#define MAX_DATA        (4096)                                                      // Bytes a command or reply carries
#define LINE_SIZE       (DSP_WIDTH * 9 + 64)                                        // (A LINE, with every pixel different)
#define TIMEOUT_MS      (10000)                                                     // Silence : the log comes back.
#define TIME_SLICE_MS   (20)                                                        // Longest CTLUpdate() runs for

static char command[LINE_SIZE];                                                     // The line coming in
static int commandLength = 0;
static char reply[LINE_SIZE];                                                       // The line going out
static uint8_t data[MAX_DATA];
static bool connected = false;
static uint32_t lastCommand;

// *******************************************************************************************
//
//                                      Arguments
//
// *******************************************************************************************

static char *arguments[4];
static int argumentCount;

#define CTL_OWN_Zero
#define CTL_OWN_Report
#define CTL_OWN_Profile
#define CTL_NO_Zero
#define CTL_NO_Profile
static bool waiting = false;                                                        // For the ROMs : there is no machine
static const CTLMENU *menu = NULL;
#include "control_shared.h"

// *******************************************************************************************
//
//                                      Aquarius+ commands
//
// *******************************************************************************************

static void _Registers(void) {
    const uint16_t values[] = { z80.af.w,z80.bc.w,z80.de.w,z80.hl.w,z80.ix.w,z80.iy.w,z80.sp.w,z80.pc,
                                z80.af_.w,z80.bc_.w,z80.de_.w,z80.hl_.w };
    _Reply("OK");
    for (int i = 0;i < 12;i++) _AddText(" %04X",values[i]);
    _AddText(" %02X",z80.i);_AddText(" %02X",(z80.r & 0x7F) | z80.r7);_AddText(" %X",z80.im);_AddText(" %X",z80.iff1);
}

static void _SetRegister(void) {
    static const struct { const char *name;uint16_t *value; } pairs[] = {
        { "AF",&z80.af.w },{ "BC",&z80.bc.w },{ "DE",&z80.de.w },{ "HL",&z80.hl.w },
        { "IX",&z80.ix.w },{ "IY",&z80.iy.w },{ "SP",&z80.sp.w },{ "PC",&z80.pc },{ NULL,NULL }
    };
    static const struct { const char *name;uint8_t *value; } bytes[] = {
        { "A",&z80.af.b.h },{ "F",&z80.af.b.l },{ "B",&z80.bc.b.h },{ "C",&z80.bc.b.l },
        { "D",&z80.de.b.h },{ "E",&z80.de.b.l },{ "H",&z80.hl.b.h },{ "L",&z80.hl.b.l },{ "I",&z80.i },{ NULL,NULL }
    };
    uint32_t value;
    if (argumentCount < 3 || !_Number(2,&value)) { _Error("arguments",0);return; }
    char *r = arguments[1];
    for (char *p = r;*p != '\0';p++) *p = toupper(*p);
    bool found = false;
    for (int i = 0;pairs[i].name != NULL;i++) if (strcmp(r,pairs[i].name) == 0) { *pairs[i].value = value;found = true; }
    for (int i = 0;bytes[i].name != NULL;i++) if (strcmp(r,bytes[i].name) == 0) { *bytes[i].value = value;found = true; }
    if (strcmp(r,"R") == 0) { z80.r = value;z80.r7 = value & 0x80;found = true; }
    if (!found) { _Error("register",0);return; }
    if (strcmp(r,"PC") == 0) z80.halted = false;
    _Reply("OK");
}

static void _Peek(void) {
    uint32_t address,count;
    if (!_Number(1,&address) || !_Number(2,&count) || count > MAX_DATA) { _Error("arguments",0);return; }
    for (uint32_t i = 0;i < count;i++) data[i] = AQReadMemory(address + i);
    _Reply("OK ");
    _AddHex(data,count);
}

static void _Poke(void) {
    uint32_t address;
    int count = _Bytes(2,data,MAX_DATA);
    if (!_Number(1,&address) || count < 0) { _Error("arguments",0);return; }
    for (int i = 0;i < count;i++) AQWriteMemory(address + i,data[i]);
    _Reply("OK");
}

static void _PageRead(void) {
    uint32_t page,offset,count;
    if (!_Number(1,&page) || !_Number(2,&offset) || !_Number(3,&count) || page > 63 || count > MAX_DATA) { _Error("arguments",0);return; }
    for (uint32_t i = 0;i < count;i++) data[i] = AQReadPage(page,offset + i);
    _Reply("OK ");
    _AddHex(data,count);
}

static void _PageWrite(void) {
    uint32_t page,offset;
    int count = _Bytes(3,data,MAX_DATA);
    if (!_Number(1,&page) || !_Number(2,&offset) || page > 63 || count < 0) { _Error("arguments",0);return; }
    for (int i = 0;i < count;i++) AQWritePage(page,offset + i,data[i]);
    _Reply("OK");
}

static void _Ports(void) {
    for (int i = 0;i < 32;i++) data[i] = AQPeekPort(0xE0 + i);
    _Reply("OK ");
    _AddHex(data,32);
}

static void _Out(void) {
    uint32_t port,value;
    if (!_Number(1,&port) || !_Number(2,&value)) { _Error("arguments",0);return; }
    AQWritePort(port,value);
    _Reply("OK");
}

//
//      A message to the ESP32, through its ports as a program sends one, and the reply. (Pause
//      first, or a program may take it.)
//
static void _ESP32(void) {
    int count = _Bytes(1,data,MAX_DATA);
    if (count < 1) { _Error("arguments",0);return; }
    while (AQPeekPort(0xF4) & 1) AQReadPort(0xF5);                                  // (Nothing left from before.)
    AQWritePort(0xF4,0x80);
    for (int i = 0;i < count;i++) AQWritePort(0xF5,data[i]);
    ESPWaitForReply();
    count = 0;
    while (count < MAX_DATA && (AQPeekPort(0xF4) & 1)) data[count++] = AQReadPort(0xF5);
    _Reply("OK ");
    _AddHex(data,count);
}

static void _In(void) {
    uint32_t port,count = 1;
    if (!_Number(1,&port) || (argumentCount > 2 && !_Number(2,&count)) || count > MAX_DATA) { _Error("arguments",0);return; }
    for (uint32_t i = 0;i < count;i++) data[i] = AQReadPort(port);
    _Reply("OK ");
    _AddHex(data,count);
}

static void _Joystick(void) {
    uint32_t n,value;
    if (!_Number(1,&n) || !_Number(2,&value) || n > 1) { _Error("arguments",0);return; }
    AQHoldController(n,value);
    _Reply("OK");
}

static void _Report(void) {                                                         // As if from a device plugged in
    static uint8_t report[MAX_REPORT];
    uint32_t id;
    int count = (argumentCount > 3) ? _Bytes(3,report,MAX_REPORT) : 0;
    if (argumentCount < 3 || !_Number(2,&id) || count < 0) { _Error("arguments",0);return; }
    USBREPORT r = { .type = arguments[1][0],.device = 99,.vid = id >> 16,.pid = id,.data = report,.length = count };
    USBPretend(&r);
    _Reply("OK");
}

static void _KeyboardController(void) {
    uint32_t on;
    if (!_Number(1,&on)) { _Error("arguments",0);return; }
    AQSetKeyboardController(on != 0);
    _Reply("OK");
}

static void _Type(void) {
    int count = (argumentCount > 1) ? _Bytes(1,data,MAX_DATA) : 0;
    if (count < 0) { _Error("arguments",0);return; }
    if (count > 0 && !AQType(data,count)) { _Error("no room",0);return; }
    _Reply("OK");_AddText(" %X",AQTypingLeft());
}

static void _Cartridge(void) {
    char name[FS_MAXFILENAMESIZE+1];
    if (argumentCount > 1 && !_Name(1,name)) { _Error("arguments",0);return; }
    const char *problem = AQLoadCartridge(argumentCount > 1 ? name : NULL);
    if (problem != NULL) { _Error(problem,0);return; }
    _Reply("OK");
}

//
//      TAPE ["-" or a name] : replies with how far it is, and its name.
//
static void _Tape(void) {
    char name[FS_MAXFILENAMESIZE+1];
    if (argumentCount > 1 && strcmp(arguments[1],"-") == 0) AQLoadTape(NULL);
    else if (argumentCount > 1) {
        if (!_Name(1,name)) { _Error("arguments",0);return; }
        const char *problem = AQLoadTape(name);
        if (problem != NULL) { _Error(problem,0);return; }
    }
    _Reply("OK");_AddText(" %X ",AQGetTapePercent());strcat(reply,AQGetTapeName());
}

void CTLSetMenu(const CTLMENU *m) { menu = m; }

static void _Menu(void) {
    _Reply("OK");
    if (menu == NULL || !menu->isOpen()) return;
    _AddText(" %X ",menu->selected());
    for (int row = 0;row < menu->rows;row++) _AddHex((const uint8_t *)menu->text(row),menu->columns);
}

static void _Screen(void) {
    static uint8_t text[2048],colours[2048];
    int columns,rows;
    AQVGetText(text,colours,&columns,&rows);
    _Reply("OK");_AddText(" %X",columns);_AddText(" %X ",rows);
    _AddHex(text,columns * rows);
}

static void _Speed(void) {
    uint32_t n,turbo = AQGetTurbo();
    if (argumentCount > 1) {
        if (!_Number(1,&n) || n > AQ_MAX_SPEED || (argumentCount > 2 && !_Number(2,&turbo))) { _Error("arguments",0);return; }
        AQSetSpeed(n);
        AQSetTurbo(turbo != 0);
    }
    _Reply("OK");_AddText(" %X",AQGetRunSpeed());
}

static void _Run(void) {
    uint32_t frames;
    if (!_Number(1,&frames)) { _Error("arguments",0);return; }
    AQRunFrames(frames);
    AQDrawNextFrame();                                                              // (So a picture is of now.)
    _Reply("OK");
}

static void _Reset(void) {
    uint32_t cold = 0,skip = 0;
    _Number(1,&cold);_Number(2,&skip);
    if (skip != 0) AQRestart(cold != 0); else AQReset(cold != 0);
    _Reply("OK");
}

static void _Test(void) {
    uint32_t what;
    if (!_Number(1,&what) || what > 2) { _Error("arguments",0);return; }
    if (what == 0) AQEndTest();
    if (what == 1) AQStartLoadedTest();
    int exitCode,length;
    const char *text = AQGetTestOutput(&exitCode,&length);
    _Reply("OK");
    if (exitCode < 0) strcat(reply," -"); else _AddText(" %X",exitCode);
    if (length > 0) { strcat(reply," ");_AddHex((const uint8_t *)text,length); }
}

static void _Statistics(void) {
    const AQSTATISTICS *s = AQGetStatistics();
    snprintf(reply,LINE_SIZE,"OK %llX %llX %llX %X %X %X",(unsigned long long)COMClockMicroseconds(),
             (unsigned long long)s->cycles,(unsigned long long)s->busy,(unsigned)s->frames,(unsigned)s->drawn,
             (unsigned)COMGetFreeSystemMemory());
}

static void _LineTimes(void) {
    AQVLINETIMES t;
    AQVGetLineTimes(&t);
    snprintf(reply,LINE_SIZE,"OK %llX %X %X %X %llX",(unsigned long long)t.cycles,(unsigned)t.lines,(unsigned)t.slowest,(unsigned)t.cyclesPerUs,
             (unsigned long long)t.making);
}

// *******************************************************************************************
//
//                                      Commands
//
// *******************************************************************************************

static void _Execute(void) {
    argumentCount = 0;                                                              // Split into words.
    char *p = command;
    while (*p != '\0' && argumentCount < 4) {
        while (*p == ' ') p++;
        if (*p == '\0') break;
        arguments[argumentCount++] = p;
        while (*p != ' ' && *p != '\0') p++;
        if (*p == ' ') *p++ = '\0';
    }
    if (argumentCount == 0) return;                                                 // (Blank : no reply.)
    char *word = arguments[0];
    for (char *q = word;*q != '\0';q++) *q = toupper(*q);
    if (strcmp(word,"HELLO") == 0) {
        connected = true;COMSetLogging(false);
        snprintf(reply,LINE_SIZE,"OK AQPLUSCONTROL %d",VERSION);
    } else if (!connected) {                                                        // Anything else first : ignored.
        return;
    } else if (waiting && strcmp(word,"STATUS") == 0) { _Reply("OK 1 0 0");                 // Paused
    } else if (waiting && !_IsForFiles(word)) { _Error("it is waiting for its ROMs",0);
    } else if (strcmp(word,"BYE") == 0) { _Reply("OK"); }
    else if (strcmp(word,"STATUS") == 0) { _Reply("OK");_AddText(" %d",AQIsPaused());_AddText(" %X",AQFramesLeft());_AddText(" %X",AQGetFrameCount()); }
    else if (strcmp(word,"REGS") == 0) _Registers();
    else if (strcmp(word,"SETREG") == 0) _SetRegister();
    else if (strcmp(word,"PEEK") == 0) _Peek();
    else if (strcmp(word,"POKE") == 0) _Poke();
    else if (strcmp(word,"PAGEREAD") == 0) _PageRead();
    else if (strcmp(word,"PAGEWRITE") == 0) _PageWrite();
    else if (strcmp(word,"PORTS") == 0) _Ports();
    else if (strcmp(word,"OUT") == 0) _Out();
    else if (strcmp(word,"ESP32") == 0) _ESP32();
    else if (strcmp(word,"IN") == 0) _In();
    else if (strcmp(word,"RESET") == 0) _Reset();
    else if (strcmp(word,"PAUSE") == 0) { AQPause(true);AQDrawNextFrame();_Reply("OK"); }
    else if (strcmp(word,"RESUME") == 0) { AQPause(false);_Reply("OK"); }
    else if (strcmp(word,"RUN") == 0) _Run();
    else if (strcmp(word,"SPEED") == 0) _Speed();
    else if (strcmp(word,"JOY") == 0) _Joystick();
    else if (strcmp(word,"REPORT") == 0) _Report();
    else if (strcmp(word,"KEYSJOY") == 0) _KeyboardController();
    else if (strcmp(word,"CARTRIDGE") == 0) _Cartridge();
    else if (strcmp(word,"TAPE") == 0) _Tape();
    else if (strcmp(word,"MENU") == 0) _Menu();
    else if (strcmp(word,"TEST") == 0) _Test();
    else if (strcmp(word,"TYPE") == 0) _Type();
    else if (strcmp(word,"SCREEN") == 0) _Screen();
    else if (strcmp(word,"STATS") == 0) _Statistics();
    else if (strcmp(word,"LINETIMES") == 0) _LineTimes();
    else if (_SharedCommand(word)) { }
    else _Error("unknown command",0);
    strcat(reply,"\n");
    COMSerialWriteBlock((const uint8_t *)reply,strlen(reply));
    if (strcmp(word,"BYE") == 0) { connected = false;COMSetLogging(true); }
}

/**
 * @brief      Do any commands that have come in, for up to 20ms.
 */
void CTLUpdate(void) {
    uint32_t start = COMClock();
    int c;
    while (COMClock() - start < TIME_SLICE_MS && (c = COMSerialRead()) >= 0) {
        if (c == '\n' || c == '\r') {
            command[commandLength] = '\0';
            if (commandLength > 0) {
                _Execute();
                lastCommand = COMClock();                                           // (Afterwards, as some take a while.)
            }
            commandLength = 0;
        } else if (commandLength < LINE_SIZE - 1) {
            command[commandLength++] = c;
        }
    }
    if (connected && COMClock() - lastCommand > TIMEOUT_MS) {                       // Gone quiet : the log back.
        connected = false;COMSetLogging(true);
    }
}
