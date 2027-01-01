// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      menu.c
//      Purpose :   The menu : resetting, and the emulator's settings.
//      Date :      23rd December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Print Screen opens it, over the Aquarius+'s display, and the Aquarius+ stops (and is
//      silent) while it is open.
//
//          Up, down                        Move
//          Return                          Do what is chosen, or change it
//          Left, right                     Change it
//          Print Screen, or Escape         Close it
//
//      Keys come from the keyboard's handler, so the Aquarius+ sees none that are pressed while
//      it is open, nor Print Screen at any time. It is drawn with the debugger's font, as the other emulators' are.
//      The commit the emulator was built from (commit.cmake) is in the frame, bottom right.
//

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "menu.h"
#include "aquarius_module.h"
#include "aqvideo_module.h"
#include "display_module.h"
#include "esp32_module.h"
#include "network_module.h"
#include "sound_module.h"
#include "storage_module.h"
#include "usb_keycodes.h"
#ifdef CPU_DEBUGGER
#include "z80_debugger.h"
#endif

#define COLUMNS         (MEN_COLUMNS)                                           // Characters across
#define ROWS            (MEN_ROWS)                                              // and down
#define FIRST_ROW       (2)                                                         // Of the items
#define VALUE_COLUMN    (22)                                                        // Where their values are
#define LIST_ROWS       (ROWS - FIRST_ROW - 2)                                      // Of the list of cartridges
#define MAX_ENTRIES     (256)
#define SCALE           (3)                                                         // Pixel size
#define CELL_WIDTH      (6 * SCALE)                                                 // A character's size
#define CELL_HEIGHT     (8 * SCALE)
#define BOX_WIDTH       ((COLUMNS + 2) * CELL_WIDTH)                                      // With a character's border
#define BOX_HEIGHT      ((ROWS + 2) * CELL_HEIGHT)
#define BOX_X           ((DSP_WIDTH - BOX_WIDTH) / 2)
#define BOX_Y           ((DSP_HEIGHT - BOX_HEIGHT) / 2)

#define PORT_VCTRL      (0x0)                                                       // $E0
#define PORT_PALSEL     (0xA)                                                       // $EA, $EB : the palette
#define PORT_PALDATA    (0xB)

#define COLOUR_BORDER   (0x33BBCC)
#define COLOUR_PAPER    (0x222266)
#define COLOUR_INK      (0xFFFFFF)
#define COLOUR_TITLE    (0xFFFF11)
#define COLOUR_OTHER    (0x808080)

typedef struct {
    const char *name;                                                               // NULL for a gap
    void (*value)(char *buffer,int size);                                           // What it is now, or NULL
    void (*change)(int direction);                                                  // Left (-1) or right (1), or NULL
    void (*choose)(void);                                                           // Return, or NULL : the same as right
} ITEM;

typedef struct {
    char name[FS_MAXFILENAMESIZE+1];
    bool isDirectory;
    bool isOther;                                                                   // Not one that this can use
} ENTRY;

static bool open = false;
static bool changed = false;                                                        // It needs drawing.
static bool settingsChanged = false;                                                // They need saving.
static NETSTATE networkState;                                                       // When it was last drawn
static bool redraw = false;                                                         // The Aquarius+'s display does too.
static int selected = 0;
static bool browsing = false;                                                       // Choosing a cartridge
static ENTRY *entries = NULL;                                                       // What is in the directory
static int entryCount,entry,top;                                                    // How many, the one chosen, the first shown
static char directory[FS_MAXFILENAMESIZE+1] = "";                                   // Where it is looking
enum { CARTRIDGE,PROGRAM,TAPE };
static int choosing = CARTRIDGE;                                                    // Which the list is for
static char message[COLUMNS+1] = "";                                                // Said until the next key
static char text[ROWS][COLUMNS+1];                                                  // What is shown
static char shown[ROWS][COLUMNS];                                                   // What is on the display already
static uint8_t shownLit[ROWS];                                                         // and the row that is chosen
static bool drawBox = true;                                                         // None of it is

// *******************************************************************************************
//
//                                      What it can do
//
// *******************************************************************************************

static void _Say(const char *format,...) {
    va_list args;
    va_start(args,format);
    vsnprintf(message,sizeof(message),format,args);
    va_end(args);
}

static void _WarmReset(void) { MENClose();AQRestart(false); }
static void _ColdReset(void) { MENClose();AQRestart(true); }

//
//      Speed : normal, never slower than 7.16MHz, or as fast as it will go.
//
static void _Speed(char *buffer,int size) {
    int speed = AQGetRunSpeed();
    if (speed > 1) snprintf(buffer,size,"%d times",speed);                          // (-speed or control.py)
    else snprintf(buffer,size,"%s",(speed == 0) ? "Turbo" : AQGetTurbo() ? "7.16MHz" : "Normal");
}

static void _ChangeSpeed(int direction) {
    int now = (AQGetRunSpeed() == 0) ? 2 : AQGetTurbo() ? 1 : 0;
    now = (now + direction + 3) % 3;
    AQSetTurbo(now == 1);
    AQSetSpeed(now == 2 ? 0 : 1);
}

static void _OnOff(char *buffer,int size,bool on) { snprintf(buffer,size,"%s",on ? "On" : "Off"); }

//
//      The cursor keys, and Insert to Page Down above them, as the first hand controller.
//
static void _Controller(char *buffer,int size) { _OnOff(buffer,size,AQGetKeyboardController()); }
static void _ChangeController(int direction) { AQSetKeyboardController(!AQGetKeyboardController()); }

//
//      The mouse's speed : its movement is divided by 1 to 8.
//
static void _MouseSpeed(char *buffer,int size) { snprintf(buffer,size,"1/%d",AQGetMouseDivisor()); }

static void _ChangeMouseSpeed(int direction) {
    AQSetMouseDivisor((AQGetMouseDivisor() - 1 - direction + AQ_MOUSE_SPEEDS) % AQ_MOUSE_SPEEDS + 1);
}

static void _Skip(char *buffer,int size) { _OnOff(buffer,size,AQGetSkipStart()); }
static void _ChangeSkip(int direction) { AQSetSkipStart(!AQGetSkipStart()); }

//
//      The video timing : the wide one shows more of the border at the sides.
//
static void _Timing(char *buffer,int size) { snprintf(buffer,size,"%s",AQVIsWide() ? "704 x 480" : "640 x 480"); }

static void _ChangeTiming(int direction) {
    AQVSetWide(!AQVIsWide());
    redraw = true;                                                                  // (So that it is seen at once)
}

//
//      A text screenshot : the text and colour memory, 1K of each (or 2K in 80 columns), palette
//      0, and VCTRL's bits 6, 5 and 0. BASIC's LOAD SCREEN reads it. It is screenshot.scr in the
//      root directory, or the first of screenshot2.scr... that isn't there.
//
static void _Screenshot(void) {
    static uint8_t data[4096 + 33];
    char name[64];
    FSOBJECTINFO info;
    int size = 0,n = 1;
    uint8_t control = AQVGetControl(),chosen = AQVReadPort(PORT_PALSEL);
    bool is80 = (control & AQV_80_COLUMNS) != 0;
    if (!(control & AQV_TEXT)) { _Say("There is no text on the screen");return; }
    if (!STGIsAvailable()) { _Say("There is no storage");return; }

    for (int page = 0;page < (is80 ? 2 : 1);page++) {
        if (is80) AQVWritePort(PORT_VCTRL,(control & ~AQV_PAGE) | (page ? AQV_PAGE : 0));
        memcpy(data + size,AQVTextWindow(0),1024);
        memcpy(data + size + 1024,AQVTextWindow(1),1024);
        size += 2048;
    }
    AQVWritePort(PORT_VCTRL,control);
    for (int i = 0;i < 32;i++) { AQVWritePort(PORT_PALSEL,i);data[size++] = AQVReadPort(PORT_PALDATA); }
    AQVWritePort(PORT_PALSEL,chosen);
    data[size++] = control & (AQV_80_COLUMNS | AQV_REMAP_BORDER | AQV_TEXT);

    strcpy(name,ESP_HOME "/screenshot.scr");
    while (FSStatus(name,&info) == 0) snprintf(name,sizeof(name),ESP_HOME "/screenshot%d.scr",++n);
    int32_t h = FSOpenMode(name,FSMODE_WRITE | FSMODE_NEW);
    bool ok = h >= 0 && FSWrite(h,data,size) == size;
    if (h >= 0 && FSClose(h) < 0) ok = false;
    if (ok) _Say("Saved as %s",strrchr(name,'/') + 1); else _Say("It can't be saved");
}

//
//      The network : off, its address, or why it hasn't one. (It is redrawn if that changes.)
//
static void _Network(char *buffer,int size) {
    static const char *states[] = { "Off","Not working","No cable","No address yet" };
    networkState = NETGetState();
    snprintf(buffer,size,"%s",(networkState == NET_READY) ? NETGetAddress() : states[networkState]);
}

static void _ChangeNetwork(int direction) { NETSetOn(!NETIsOn()); }

static void _Zone(char *buffer,int size) { snprintf(buffer,size,"%s",NETGetZoneName()); }
static void _ChangeZone(int direction) { NETSetZone((NETGetZone() + direction + NET_ZONES) % NET_ZONES); }

static void _BrowseCartridges(void);
static void _BrowsePrograms(void);
static void _BrowseTapes(void);
static void _Cartridge(char *buffer,int size);

static void _Tape(char *buffer,int size) { snprintf(buffer,size,"%s",AQGetTapeName()[0] ? AQGetTapeName() : "None"); }
static void _TapeAt(char *buffer,int size) { snprintf(buffer,size,"%d%%",AQGetTapePercent()); }
static void _TapeSpeed(char *buffer,int size) { snprintf(buffer,size,"%s",AQGetTapeFast() ? "Fast" : "Real speed"); }
static void _ChangeTapeSpeed(int direction) { AQSetTapeFast(!AQGetTapeFast()); }

static const ITEM items[] = {
    { "Reset",NULL,NULL,_WarmReset },
    { "Reset, clearing memory",NULL,NULL,_ColdReset },
    { "Run a program",NULL,NULL,_BrowsePrograms },
    { NULL,NULL,NULL,NULL },
    { "Speed",_Speed,_ChangeSpeed,NULL },
    { "Video",_Timing,_ChangeTiming,NULL },
    { "Skip first screen",_Skip,_ChangeSkip,NULL },
    { "Hand control by keys",_Controller,_ChangeController,NULL },
    { "Mouse speed",_MouseSpeed,_ChangeMouseSpeed,NULL },
    { "Network",_Network,_ChangeNetwork,NULL },
    { "Time zone",_Zone,_ChangeZone,NULL },
    { NULL,NULL,NULL,NULL },
    { "Cartridge",_Cartridge,NULL,_BrowseCartridges },
    { "Tape",_Tape,NULL,_BrowseTapes },
    { "Rewind it",_TapeAt,NULL,AQRewindTape },
    { "Tapes load",_TapeSpeed,_ChangeTapeSpeed,NULL },
    { "Save the text screen",NULL,NULL,_Screenshot },
    { "Close",NULL,NULL,MENClose }
};

#define ITEMS           ((int)(sizeof(items) / sizeof(ITEM)))

// *******************************************************************************************
//
//                          Choosing a cartridge, a tape or a program
//
// *******************************************************************************************

//
//      For a cartridge it lists "(none)", the directories, and the .rom and .bin files. Choosing one puts
//      it in and turns the Aquarius+ off and on. For a tape it is "(none)" and .caq files. For a program it lists .baq, .aqx and .bas files :
//      choosing one takes any cartridge out, turns it off and on, and types CD and RUN.
//
static int _Compare(const void *a,const void *b) {
    const ENTRY *ea = a,*eb = b;
    if (ea->isDirectory != eb->isDirectory) return ea->isDirectory ? -1 : 1;
    if (ea->isOther != eb->isOther) return ea->isOther ? 1 : -1;
    return strcasecmp(ea->name,eb->name);
}

static bool _IsWanted(const char *name) {
    static const char *kinds[][4] = { { ".rom",".bin",NULL },{ ".baq",".aqx",".bas",NULL },{ ".caq",NULL } };
    const char *type = strrchr(name,'.');
    if (type == NULL) return false;
    for (const char **t = kinds[choosing];*t != NULL;t++) if (strcasecmp(type,*t) == 0) return true;
    return false;
}

static void _AddEntry(const char *name,bool isDirectory) {
    strcpy(entries[entryCount].name,name);
    entries[entryCount].isOther = false;entries[entryCount++].isDirectory = isDirectory;
}

/**
 * @brief      Add what is in the directory. All of it is shown, so that one with nothing for this in it doesn't look
 *             empty. What can't be used is grey, after the rest, and doesn't take the last quarter of the room.
 */
static void _AddFound(const char *name,bool isDirectory,bool isWanted) {
    if (!isDirectory && !isWanted && entryCount >= MAX_ENTRIES * 3 / 4) return;
    _AddEntry(name,isDirectory);
    entries[entryCount - 1].isOther = !isDirectory && !isWanted;
}

static void _ReadDirectory(void) {
    entryCount = entry = top = 0;
    if (choosing != PROGRAM) _AddEntry("(none)",false);
    if (strcmp(directory,"/") != 0) _AddEntry("..",true);
    int first = entryCount;
    int32_t h = FSOpenDirectory(directory);
    if (h < 0) return;
    FSOBJECTINFO info;
    int32_t e;
    while (entryCount < MAX_ENTRIES && ((e = FSReadDirectory(h,&info)) == 0 || e == FSERR_BADNAME)) {
        if (e != 0 || info.name[0] == '.' || info.isHidden) continue;
        _AddFound(info.name,info.isDirectory,_IsWanted(info.name));
    }
    FSCloseDirectory(h);
    qsort(entries + first,entryCount - first,sizeof(ENTRY),_Compare);
}

static void _Browse(int kind) {
    FSOBJECTINFO info;
    if (!STGIsAvailable()) { _Say("There is no storage");return; }
    if (entries == NULL) entries = malloc(sizeof(ENTRY) * MAX_ENTRIES);
    if (entries == NULL) { _Say("There is no memory for it");return; }
    if (directory[0] == '\0') strcpy(directory,(FSStatus("/software/aquarius-plus",&info) == 0 && info.isDirectory) ? "/software/aquarius-plus" : "/");
    browsing = true;choosing = kind;
    _ReadDirectory();
}

static void _BrowseCartridges(void) { _Browse(CARTRIDGE); }
static void _BrowsePrograms(void) { _Browse(PROGRAM); }
static void _BrowseTapes(void) { _Browse(TAPE); }

/**
 * @brief      Turn it off and on, and run a program, in its own directory. (RETURN is for the first screen.)
 */
static void _RunProgram(const char *name) {
    char line[FS_MAXFILENAMESIZE * 2 + 32];
    const int home = strlen(ESP_HOME);                                              // What the Aquarius sees as its card
    const char *where = directory + home;
    if (strncasecmp(directory,ESP_HOME,home) != 0 || (*where != '/' && *where != '\0')) { _Say("It has to be in " ESP_HOME);return; }
    AQLoadCartridge(NULL);
    _ColdReset();
    snprintf(line,sizeof(line),"\rCD \"%s\"\rRUN \"%s\"\r",(*where != '\0') ? where : "/",name);
    if (!AQType((const uint8_t *)line,strlen(line))) LOG("No room to type it");
}

static void _Cartridge(char *buffer,int size) { snprintf(buffer,size,"%s",AQGetCartridgeName()[0] ? AQGetCartridgeName() : "None"); }

/**
 * @brief      Return, on the list.
 */
static void _ChooseEntry(void) {
    if (entryCount == 0) return;
    ENTRY *e = &entries[entry];
    if (e->isOther) { _Say("That file can't be used here");return; }
    char name[FS_MAXFILENAMESIZE+1];
    const char *problem = NULL;
    if (e->isDirectory && strcmp(e->name,"..") == 0) {                              // Up a directory
        char *slash = strrchr(directory,'/');
        slash[slash == directory ? 1 : 0] = '\0';
        _ReadDirectory();
        return;
    }
    if (strlen(directory) + strlen(e->name) + 1 > FS_MAXFILENAMESIZE) { _Say("The name is too long");return; }
    strcpy(name,directory);
    if (name[1] != '\0') strcat(name,"/");
    strcat(name,e->name);
    if (e->isDirectory) { strcpy(directory,name);_ReadDirectory();return; }         // Into one
    if (choosing == PROGRAM) { _RunProgram(e->name);return; }
    if (choosing == TAPE) {                                                         // Put it in, and go on. CLOAD loads it.
        problem = AQLoadTape(entry == 0 ? NULL : name);
        if (problem != NULL) _Say("%s",problem); else browsing = false;
        return;
    }
    problem = AQLoadCartridge(entry == 0 ? NULL : name);
    if (problem != NULL) { _Say("%s",problem);return; }
    _ColdReset();
}

// *******************************************************************************************
//
//                                         Drawing
//
// *******************************************************************************************

static void _Print(int row,int column,const char *s) {
    for (;*s != '\0' && column < COLUMNS;column++) text[row][column] = *s++;
}

/**
 * @brief      Draw a character on the frame buffer.
 */
static void _DrawCharacter(uint8_t *fb,int column,int row,uint8_t c,uint32_t ink,uint32_t paper) {
    uint8_t *start = fb + (BOX_Y + (row + 1) * CELL_HEIGHT) * DSP_STRIDE + (BOX_X + (column + 1) * CELL_WIDTH) * DSP_BYTES_PER_PIXEL;
    const uint8_t *glyph = commonFont + ((c < 0x20 || c > 0x7E ? '?' : c) - 0x20) * 5;
    for (int line = 0;line < CELL_HEIGHT;line++) {
        uint8_t *p = start + line * DSP_STRIDE;
        for (int i = 0;i < CELL_WIDTH;i++) {
            const bool on = i / SCALE < 5 && (glyph[i / SCALE] & (1 << (line / SCALE)));
            const uint32_t colour = on ? ink : paper;
            *p++ = colour;*p++ = colour >> 8;*p++ = colour >> 16;
        }
    }
}

/**
 * @brief      Is a row of the list a file that can't be used ?
 */
static bool _IsOther(int row) {
    const int i = top + row - FIRST_ROW;
    return browsing && row >= FIRST_ROW && row < FIRST_ROW + LIST_ROWS && i < entryCount && entries[i].isOther;
}

/**
 * @brief      Work out what is shown, and draw it.
 */
static void _Draw(void) {
    memset(text,' ',sizeof(text));
    for (int row = 0;row < ROWS;row++) text[row][COLUMNS] = '\0';
    if (browsing) {
        _Print(0,(COLUMNS - 9) / 2,choosing == PROGRAM ? " Program" : choosing == TAPE ? "  Tape" : "Cartridge");
        _Print(1,0,directory);
        if (entry < top) top = entry;
        if (entry >= top + LIST_ROWS) top = entry - LIST_ROWS + 1;
        for (int i = 0;i < LIST_ROWS && top + i < entryCount;i++) {
            _Print(FIRST_ROW + i,1,entries[top + i].name);
            int length = strlen(entries[top + i].name);
            if (entries[top + i].isDirectory) _Print(FIRST_ROW + i,length + 1,"/");
        }
    } else _Print(0,(COLUMNS - 9) / 2,"Aquarius+");
    for (int i = 0;i < ITEMS && !browsing;i++) {
        if (items[i].name == NULL) continue;
        _Print(FIRST_ROW + i,1,items[i].name);
        if (items[i].value != NULL) {
            char value[COLUMNS+1];
            items[i].value(value,sizeof(value));
            int column = COLUMNS - (int)strlen(value),first = strlen(items[i].name) + 2;
            if (column > VALUE_COLUMN) column = VALUE_COLUMN;                       // A long one starts further left
            _Print(FIRST_ROW + i,column < first ? first : column,value);
        }
    }
    _Print(ROWS - 2,(COLUMNS - (int)strlen(message)) / 2,message);
    _Print(ROWS - 1,0,browsing ? "RETURN chooses, ESC goes back" : "RETURN or arrows change, ESC closes");

    uint8_t *fb = DSPGetFrameBuffer();
    if (fb == NULL) return;
    if (drawBox) DSPFillRect(BOX_X,BOX_Y,BOX_WIDTH,BOX_HEIGHT,COLOUR_BORDER);
    for (int row = 0;row < ROWS;row++) {                                            // Only what has changed, or it flashes
        const bool lit = row == MENGetSelected();
        const bool isOther = _IsOther(row);
        const uint8_t look = lit | (isOther << 1);
        if (!drawBox && look == shownLit[row] && memcmp(shown[row],text[row],COLUMNS) == 0) continue;
        memcpy(shown[row],text[row],COLUMNS);shownLit[row] = look;
        const uint32_t colour = isOther ? COLOUR_OTHER : (row == 0) ? COLOUR_TITLE : COLOUR_INK,ink = lit ? COLOUR_PAPER : colour,paper = lit ? colour : COLOUR_PAPER;
        for (int column = 0;column < COLUMNS;column++) _DrawCharacter(fb,column,row,text[row][column],ink,paper);
        if (!drawBox) DSPFlush(BOX_Y + (row + 1) * CELL_HEIGHT,CELL_HEIGHT);
    }
    if (!drawBox) return;
    const char *commit = AQBuildCommit();                                              // In the frame's bottom edge, on the right
    int start = COLUMNS + 1 - (int)strlen(commit);
    for (int i = 0;commit[i] != '\0';i++) _DrawCharacter(fb,start + i,ROWS,commit[i],COLOUR_PAPER,COLOUR_BORDER);
    DSPFlush(BOX_Y,BOX_HEIGHT);
    drawBox = false;
}

// *******************************************************************************************
//
//                              Opening, closing, and its keys
//
// *******************************************************************************************

bool MENIsOpen(void) { return open; }

/**
 * @brief      Open it, if the display is the Aquarius+'s.
 */
void MENOpen(void) {
    #ifdef CPU_DEBUGGER
    if (DBGIsShowing()) return;
    #endif
    if (open) return;
    open = changed = drawBox = true;browsing = false;selected = 0;message[0] = '\0';
    SNDMute(true);
}

void MENClose(void) {
    if (!open) return;
    open = false;
    if (settingsChanged && !SETSave()) LOG("Can't save the settings");
    settingsChanged = false;
    SNDMute(AQIsPaused());
    AQSetSpeed(AQGetRunSpeed());                                                    // (Time starts again from now.)
    AQVRedrawAll();
}

/**
 * @brief      Draw it if it has changed. Call it all the time.
 *
 * @return     true if it is open, so the Aquarius+ is stopped.
 */
bool MENUpdate(void) {
    if (open && !browsing && NETGetState() != networkState) changed = true;
    if (!open || !changed) return open;
    if (redraw) { redraw = false;AQVRedrawAll();AQDrawNextFrame();AQRunFrame(true); }
    changed = false;
    _Draw();
    return true;
}

/**
 * @brief      What it is showing, for control.py.
 *
 * @return     A row of COLUMNS characters.
 */
const char *MENGetText(int row) {
    MENUpdate();
    return text[row];
}

int MENGetSelected(void) { return FIRST_ROW + (browsing ? entry - top : selected); }

/**
 * @brief      A key, when the list of cartridges is shown.
 */
static void _BrowseKey(uint8_t code) {
    switch (code) {
        case KEY_UP:        entry--;break;
        case KEY_DOWN:      entry++;break;
        case KEY_PAGEUP:    entry -= LIST_ROWS;break;
        case KEY_PAGEDOWN:  entry += LIST_ROWS;break;
        case KEY_ENTER: case KEY_KPENTER: _ChooseEntry();break;
        case KEY_ESC:       browsing = false;break;
        default:
            if (code >= KEY_A && code <= KEY_Z) for (int i = 1;i <= entryCount;i++) { // The first name with that letter, or the next
                const int e = (entry + i) % entryCount;
                if ((entries[e].name[0] | 0x20) == code - KEY_A + 'a') { entry = e;break; }
            }
    }
    if (entry >= entryCount) entry = entryCount - 1;
    if (entry < 0) entry = 0;
}

/**
 * @brief      A key has been pressed.
 *
 * @param[in]  code  Its USB code
 *
 * @return     true if it was for the menu, and the Aquarius+ shouldn't have it.
 */
bool MENKey(uint8_t code) {
    if (code == KEY_SYSRQ) {
        if (open) MENClose(); else MENOpen();
        return true;
    }
    if (!open) return false;
    const ITEM *item = &items[selected];
    int direction = (code == KEY_LEFT) ? -1 : 1;
    changed = true;message[0] = '\0';
    if (browsing) { _BrowseKey(code);return true; }
    switch (code) {
        case KEY_UP: case KEY_DOWN:                                                 // Past any gap, and round
            direction = (code == KEY_UP) ? ITEMS - 1 : 1;
            do { selected = (selected + direction) % ITEMS; } while (items[selected].name == NULL);
            break;
        case KEY_ENTER: case KEY_KPENTER:
            if (item->choose != NULL) { item->choose();break; }
            // Fall through : the same as right
            __attribute__((fallthrough));
        case KEY_LEFT: case KEY_RIGHT:
            if (item->change != NULL) { item->change(direction);settingsChanged = true; }
            break;
        case KEY_ESC:
            MENClose();break;
    }
    return true;
}
