// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      aquarius_menu.c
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
//      it is open, nor Print Screen at any time. It is drawn with default.chr, which has ASCII.
//      The commit the emulator was built from (commit.cmake) is in the frame, bottom right.
//

#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include "aquarius_module_local.h"
#include "aqvideo_module.h"
#include "display_module.h"
#include "sound_module.h"
#include "storage_module.h"
#include "usb_keycodes.h"
#include "commit.h"                                                                 // BUILD_COMMIT (made by the build)
#ifdef CPU_DEBUGGER
#include "z80_debugger.h"
#endif

#define COLUMNS         (AQ_MENU_COLUMNS)                                           // Characters across
#define ROWS            (AQ_MENU_ROWS)                                              // and down
#define FIRST_ROW       (2)                                                         // Of the items
#define VALUE_COLUMN    (22)                                                        // Where their values are
#define SCALE           (3)                                                         // Pixel size
#define CELL            (8 * SCALE)                                                 // A character's size
#define BOX_WIDTH       ((COLUMNS + 2) * CELL)                                      // With a character's border
#define BOX_HEIGHT      ((ROWS + 2) * CELL)
#define BOX_X           ((DSP_WIDTH - BOX_WIDTH) / 2)
#define BOX_Y           ((DSP_HEIGHT - BOX_HEIGHT) / 2)

#define PORT_VCTRL      (0x0)                                                       // $E0
#define PORT_PALSEL     (0xA)                                                       // $EA, $EB : the palette
#define PORT_PALDATA    (0xB)

#define COLOUR_BORDER   (0x33BBCC)
#define COLOUR_PAPER    (0x222266)
#define COLOUR_INK      (0xFFFFFF)
#define COLOUR_TITLE    (0xFFFF11)

typedef struct {
    const char *name;                                                               // NULL for a gap
    void (*value)(char *buffer,int size);                                           // What it is now, or NULL
    void (*change)(int direction);                                                  // Left (-1) or right (1), or NULL
    void (*choose)(void);                                                           // Return, or NULL : the same as right
} ITEM;

static bool open = false;
static bool changed = false;                                                        // It needs drawing.
static bool settingsChanged = false;                                                // They need saving.
static bool redraw = false;                                                         // The Aquarius+'s display does too.
static int selected = 0;
static const uint8_t *font = NULL;                                                  // default.chr
static char message[COLUMNS+1] = "";                                                // Said until the next key
static char text[ROWS][COLUMNS+1];                                                  // What is shown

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

static void _WarmReset(void) { AQMenuClose();AQRestart(false); }
static void _ColdReset(void) { AQMenuClose();AQRestart(true); }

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
    char name[32];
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

    strcpy(name,"/screenshot.scr");
    while (FSStatus(name,&info) == 0) snprintf(name,sizeof(name),"/screenshot%d.scr",++n);
    int32_t h = FSOpenMode(name,FSMODE_WRITE | FSMODE_NEW);
    bool ok = h >= 0 && FSWrite(h,data,size) == size;
    if (h >= 0 && FSClose(h) < 0) ok = false;
    if (ok) _Say("Saved as %s",name + 1); else _Say("It can't be saved");
}

static const ITEM items[] = {
    { "Reset",NULL,NULL,_WarmReset },
    { "Reset, clearing memory",NULL,NULL,_ColdReset },
    { NULL,NULL,NULL,NULL },
    { "Speed",_Speed,_ChangeSpeed,NULL },
    { "Video",_Timing,_ChangeTiming,NULL },
    { "Skip first screen",_Skip,_ChangeSkip,NULL },
    { "Hand control by keys",_Controller,_ChangeController,NULL },
    { "Mouse speed",_MouseSpeed,_ChangeMouseSpeed,NULL },
    { NULL,NULL,NULL,NULL },
    { "Save the text screen",NULL,NULL,_Screenshot },
    { "Close",NULL,NULL,AQMenuClose }
};

#define ITEMS           ((int)(sizeof(items) / sizeof(ITEM)))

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
    uint8_t *start = fb + (BOX_Y + (row + 1) * CELL) * DSP_STRIDE + (BOX_X + (column + 1) * CELL) * DSP_BYTES_PER_PIXEL;
    for (int line = 0;line < CELL;line++) {
        uint8_t bits = font[c * 8 + line / SCALE];
        uint8_t *p = start + line * DSP_STRIDE;
        for (int i = 0;i < CELL;i++) {
            uint32_t colour = (bits & (0x80 >> (i / SCALE))) ? ink : paper;
            *p++ = colour;*p++ = colour >> 8;*p++ = colour >> 16;
        }
    }
}

/**
 * @brief      Work out what is shown, and draw it.
 */
static void _Draw(void) {
    memset(text,' ',sizeof(text));
    for (int row = 0;row < ROWS;row++) text[row][COLUMNS] = '\0';
    _Print(0,(COLUMNS - 9) / 2,"Aquarius+");
    for (int i = 0;i < ITEMS;i++) {
        if (items[i].name == NULL) continue;
        _Print(FIRST_ROW + i,1,items[i].name);
        if (items[i].value != NULL) {
            char value[COLUMNS+1];
            items[i].value(value,sizeof(value));
            _Print(FIRST_ROW + i,VALUE_COLUMN,value);
        }
    }
    _Print(ROWS - 2,(COLUMNS - (int)strlen(message)) / 2,message);
    _Print(ROWS - 1,0,"RETURN or arrows change, ESC closes");

    uint8_t *fb = DSPGetFrameBuffer();
    if (fb == NULL) return;
    DSPFillRect(BOX_X,BOX_Y,BOX_WIDTH,BOX_HEIGHT,COLOUR_BORDER);
    for (int row = 0;row < ROWS;row++) {
        uint32_t ink = (row == 0) ? COLOUR_TITLE : COLOUR_INK,paper = COLOUR_PAPER;
        if (row == FIRST_ROW + selected) { paper = ink;ink = COLOUR_PAPER; }
        for (int column = 0;column < COLUMNS;column++) _DrawCharacter(fb,column,row,text[row][column],ink,paper);
    }
    const char *commit = BUILD_COMMIT;                                              // In the frame's bottom edge, on the right
    int start = COLUMNS + 1 - (int)strlen(commit);
    for (int i = 0;commit[i] != '\0';i++) _DrawCharacter(fb,start + i,ROWS,commit[i],COLOUR_PAPER,COLOUR_BORDER);
    DSPFlush(BOX_Y,BOX_HEIGHT);
}

// *******************************************************************************************
//
//                              Opening, closing, and its keys
//
// *******************************************************************************************

/**
 * @brief      Set it up.
 *
 * @param[in]  roms  The ROMs built in, for its font
 */
void AQMenuInitialise(const AQROM *roms) {
    for (;roms->name != NULL;roms++) if (strcmp(roms->name,"default.chr") == 0) font = roms->data;
}

bool AQMenuIsOpen(void) { return open; }

/**
 * @brief      Open it, if the display is the Aquarius+'s.
 */
void AQMenuOpen(void) {
    #ifdef CPU_DEBUGGER
    if (DBGIsShowing()) return;
    #endif
    if (open || font == NULL) return;
    open = changed = true;selected = 0;message[0] = '\0';
    SNDMute(true);
}

void AQMenuClose(void) {
    if (!open) return;
    open = false;
    if (settingsChanged && !AQSaveSettings()) LOG("Can't save the settings");
    settingsChanged = false;
    SNDMute(AQIsPaused());
    AQSetSpeed(AQGetRunSpeed());                                                    // (Time starts again from now.)
    AQVRedrawAll();
}

/**
 * @brief      Draw it if it has changed. Call it all the time.
 */
void AQMenuUpdate(void) {
    if (!open || !changed) return;
    if (redraw) { redraw = false;AQVRedrawAll();AQDrawNextFrame();AQRunFrame(true); }
    changed = false;
    _Draw();
}

/**
 * @brief      What it is showing, for control.py.
 *
 * @return     A row of COLUMNS characters.
 */
const char *AQMenuGetText(int row) {
    AQMenuUpdate();
    return text[row];
}

int AQMenuGetSelected(void) { return FIRST_ROW + selected; }

/**
 * @brief      A key has been pressed.
 *
 * @param[in]  code  Its USB code
 *
 * @return     true if it was for the menu, and the Aquarius+ shouldn't have it.
 */
bool AQMenuKey(uint8_t code) {
    if (code == KEY_SYSRQ) {
        if (open) AQMenuClose(); else AQMenuOpen();
        return true;
    }
    if (!open) return false;
    const ITEM *item = &items[selected];
    int direction = (code == KEY_LEFT) ? -1 : 1;
    changed = true;message[0] = '\0';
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
            AQMenuClose();break;
    }
    return true;
}
