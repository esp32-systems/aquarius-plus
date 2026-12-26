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

static int _Digit(char c) {
    c = toupper(c);
    return (c >= '0' && c <= '9') ? c - '0' : (c >= 'A' && c <= 'F') ? c - 'A' + 10 : -1;
}

//
//      An argument as a number.
//
static bool _Number(int n,uint32_t *value) {
    if (n >= argumentCount || *arguments[n] == '\0') return false;
    *value = 0;
    for (char *p = arguments[n];*p != '\0';p++) {
        int d = _Digit(*p);
        if (d < 0) return false;
        *value = (*value << 4) | d;
    }
    return true;
}

//
//      An argument as bytes (two digits each), into a buffer : returns the count, -1 if bad.
//
static int _Bytes(int n,uint8_t *buffer,int size) {
    if (n >= argumentCount) return -1;
    char *p = arguments[n];
    int count = 0;
    while (p[0] != '\0') {
        int h = _Digit(p[0]),l = (p[1] != '\0') ? _Digit(p[1]) : -1;
        if (h < 0 || l < 0 || count >= size) return -1;
        buffer[count++] = (h << 4) | l;
        p += 2;
    }
    return count;
}

//
//      An argument as a name (bytes, ended with a zero).
//
static bool _Name(int n,char *name) {
    int count = _Bytes(n,(uint8_t *)name,FS_MAXFILENAMESIZE);
    if (count < 0) return false;
    name[count] = '\0';
    return true;
}

// *******************************************************************************************
//
//                                      Replies
//
// *******************************************************************************************

static void _Reply(const char *text) {
    strcpy(reply,text);
}

static void _AddHex(const uint8_t *bytes,int count) {
    static const char hex[] = "0123456789ABCDEF";
    char *p = reply + strlen(reply);
    for (int i = 0;i < count && p - reply < LINE_SIZE - 4;i++) {
        *p++ = hex[bytes[i] >> 4];*p++ = hex[bytes[i] & 15];
    }
    *p = '\0';
}

static void _AddText(const char *format,uint32_t value) {
    int n = strlen(reply);
    snprintf(reply + n,LINE_SIZE - n,format,(unsigned)value);
}

static void _Error(const char *message,int32_t code) {
    snprintf(reply,LINE_SIZE,"ERR %s (%d)",message,(int)code);
}

// *******************************************************************************************
//
//                                      File commands
//
// *******************************************************************************************

static void _Dir(void) {
    char name[FS_MAXFILENAMESIZE+1];
    if (!_Name(1,name)) { _Error("name",0);return; }
    int32_t h = FSOpenDirectory(name[0] == '\0' ? "/" : name);
    if (h < 0) { _Error("directory",h);return; }
    _Reply("OK ");
    FSOBJECTINFO info;
    bool first = true;
    int32_t e;
    while ((e = FSReadDirectory(h,&info)) == 0 || e == FSERR_BADNAME) {
        if (e != 0) continue;                                                       // (Too long a name.)
        if (strlen(reply) + strlen(info.name) * 2 + 16 >= LINE_SIZE) break;
        if (!first) strcat(reply,",");
        first = false;
        _AddText(info.isDirectory ? "D:%X:" : "F:%X:",info.size);
        _AddHex((uint8_t *)info.name,strlen(info.name));
    }
    FSCloseDirectory(h);
}

static void _Read(void) {
    char name[FS_MAXFILENAMESIZE+1];
    uint32_t offset,count;
    if (!_Name(1,name) || !_Number(2,&offset) || !_Number(3,&count) || count > MAX_DATA) { _Error("arguments",0);return; }
    int32_t h = FSOpen(name);
    if (h < 0) { _Error("open",h);return; }
    int32_t got = FSSeek(h,offset);
    if (got >= 0) got = FSRead(h,data,count);
    FSClose(h);
    if (got < 0 && got != FSERR_EOF) { _Error("read",got);return; }
    _Reply("OK ");
    _AddHex(data,got < 0 ? 0 : got);
}

static void _Write(void) {
    char name[FS_MAXFILENAMESIZE+1];
    uint32_t offset;
    int count = _Bytes(3,data,MAX_DATA);
    if (!_Name(1,name) || !_Number(2,&offset) || count < 0) { _Error("arguments",0);return; }
    int32_t h = FSOpen(name);
    if (h < 0) { _Error("open",h);return; }
    int32_t done = FSSeek(h,offset);
    if (done >= 0) done = FSWrite(h,data,count);
    int32_t closed = FSClose(h);
    if (done != count) { _Error("write",done);return; }
    if (closed < 0) { _Error("close",closed);return; }
    _Reply("OK");
}

static void _NameCommand(int32_t (*action)(char *),const char *what) {
    char name[FS_MAXFILENAMESIZE+1];
    if (!_Name(1,name)) { _Error("name",0);return; }
    int32_t e = action(name);
    if (e < 0) _Error(what,e); else _Reply("OK");
}

static int32_t _DeleteAny(char *name) {                                             // A file, or an empty directory
    int32_t h = FSOpenDirectory(name);
    if (h >= 0) {                                                                   // It is a directory.
        FSCloseDirectory(h);
        return FSDeleteDirectory(name);
    }
    return FSDelete(name);
}

static void _Rename(void) {
    char from[FS_MAXFILENAMESIZE+1],to[FS_MAXFILENAMESIZE+1];
    if (!_Name(1,from) || !_Name(2,to)) { _Error("names",0);return; }
    int32_t e = FSRename(from,to);
    if (e < 0) _Error("rename",e); else _Reply("OK");
}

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

static void _Keys(void) {
    uint32_t modifiers;
    int count = (argumentCount > 2) ? _Bytes(2,data,6) : 0;
    if (!_Number(1,&modifiers) || count < 0) { _Error("arguments",0);return; }
    KBDHoldKeys(modifiers,data,count);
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

static void _Network(void) {
    uint32_t in;
    if (_Number(1,&in)) NETPretendCable(in != 0);
    _Reply("OK");_AddText(" %X ",NETGetState());strcat(reply,NETGetAddress());
}

static const CTLMENU *menu = NULL;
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

static void _Sound(void) {
    static int16_t samples[SOUND_RECENT * 2];
    SNDGetRecent(samples);
    _Reply("OK ");
    _AddHex((const uint8_t *)samples,sizeof(samples));
}

static void _LineTimes(void) {
    AQVLINETIMES t;
    AQVGetLineTimes(&t);
    snprintf(reply,LINE_SIZE,"OK %llX %X %X %X %llX",(unsigned long long)t.cycles,(unsigned)t.lines,(unsigned)t.slowest,(unsigned)t.cyclesPerUs,
             (unsigned long long)t.making);
}

static void _Tasks(void) {
    static COMTASKTIME tasks[24];
    int count = COMGetTaskTimes(tasks,24);
    _Reply("OK ");
    for (int i = 0;i < count;i++) {
        for (char *p = tasks[i].name;*p != '\0';p++) if (*p == ' ' || *p == ',' || *p == ':') *p = '_';
        int n = strlen(reply);
        snprintf(reply + n,LINE_SIZE - n,"%s%s:%d:%X",i ? "," : "",tasks[i].name,tasks[i].core,(unsigned)tasks[i].us);
    }
}

//
//      A line of the display, as runs of a colour : most are the same as the one above, or have
//      few, so a picture is quick to send.
//
static void _Line(void) {
    uint32_t y;
    if (!_Number(1,&y) || y >= DSP_HEIGHT) { _Error("line",0);return; }
    static const uint8_t *fb = NULL;
    if (y == 0 || fb == NULL) fb = DSPGetFrameBuffer();                             // (It waits for lines being drawn.)
    if (fb == NULL) { _Error("no display",0);return; }
    const uint8_t *p = fb + y * DSP_STRIDE;
    if (y > 0 && memcmp(p,p - DSP_STRIDE,DSP_STRIDE) == 0) { _Reply("OK =");return; }
    _Reply("OK ");
    char *out = reply + 3;
    for (int x = 0;x < DSP_WIDTH && out - reply < LINE_SIZE - 16;) {
        int start = x;
        const uint8_t *c = p + x * 3;
        while (x < DSP_WIDTH && memcmp(p + x * 3,c,3) == 0) x++;
        out += sprintf(out,"%03X%02X%02X%02X",x - start,c[2],c[1],c[0]);
    }
}

// *******************************************************************************************
//
//                                      Commands
//
// *******************************************************************************************

static bool waiting = false;                                                        // For the ROMs : there is no machine
void CTLSetWaiting(bool on) { waiting = on; }

static bool _IsForFiles(const char *word) {
    static const char *words[] = { "HELLO","BYE","DIR","READ","WRITE","ZERO","CREATE","DELETE","MKDIR","RENAME","LINE" };
    for (unsigned i = 0;i < sizeof(words) / sizeof(words[0]);i++) if (strcmp(word,words[i]) == 0) return true;
    return false;
}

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
    else if (strcmp(word,"DIR") == 0) _Dir();
    else if (strcmp(word,"READ") == 0) _Read();
    else if (strcmp(word,"WRITE") == 0) _Write();
    else if (strcmp(word,"CREATE") == 0) _NameCommand(FSCreate,"create");
    else if (strcmp(word,"DELETE") == 0) _NameCommand(_DeleteAny,"delete");
    else if (strcmp(word,"MKDIR") == 0) _NameCommand(FSCreateDirectory,"mkdir");
    else if (strcmp(word,"RENAME") == 0) _Rename();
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
    else if (strcmp(word,"NETWORK") == 0) _Network();
    else if (strcmp(word,"MENU") == 0) _Menu();
    else if (strcmp(word,"KEYS") == 0) _Keys();
    else if (strcmp(word,"TEST") == 0) _Test();
    else if (strcmp(word,"TYPE") == 0) _Type();
    else if (strcmp(word,"SCREEN") == 0) _Screen();
    else if (strcmp(word,"STATS") == 0) _Statistics();
    else if (strcmp(word,"SOUND") == 0) _Sound();
    else if (strcmp(word,"LINETIMES") == 0) _LineTimes();
    else if (strcmp(word,"TASKS") == 0) _Tasks();
    else if (strcmp(word,"LINE") == 0) _Line();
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
