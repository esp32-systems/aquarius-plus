// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      aqvideo.c
//      Purpose :   The Aquarius+'s video : registers, memory, lines and interrupts.
//      Date :      23rd December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#include <string.h>
#include "aqvideo_module_local.h"

AQVMEMORY aqvMemory __attribute__((aligned(4)));

static AQVSTATE state;                                                              // What is drawn with
static bool changed;                                                                // since the last line was drawn

static uint8_t spriteSelect;                                                        // VSPRSEL
static uint8_t paletteSelect;                                                       // VPALSEL
static uint8_t irqLine,irqMask,irqStatus;                                           // VIRQLINE, IRQMASK, IRQSTAT
static int currentLine;

#define IRQ_VBLANK      (0x01)                                                      // In IRQMASK and IRQSTAT
#define IRQ_LINE        (0x02)

static const uint16_t startPalette[16] = {                                          // The palette at power on, all four.
    0x111,0xF11,0x1F1,0xFF1,0x22E,0xF1F,0x3CC,0xFFF,0xCCC,0x3BB,0xC2C,0x419,0xFF7,0x2D4,0xB22,0x333
};

/**
 * @brief      Set a palette entry.
 *
 * @param[in]  n       0-63
 * @param[in]  colour  $RGB
 */
static void _SetPalette(int n,uint16_t colour) {
    state.palette[n] = colour;
    state.colours[n] = ((colour >> 8) & 15) * 0x110000 | ((colour >> 4) & 15) * 0x1100 | (colour & 15) * 0x11;
    changed = true;
}

/**
 * @brief      Start the output, and power on.
 */
void AQVInitialise(void) {
    AQVOutputInitialise();
    AQVReset(true);
}

/**
 * @brief      Reset the registers. The memory, the palette and the sprites are not changed by
 *             the machine's reset : they are only set when it is turned on.
 *
 * @param[in]  cold  true if it is being turned on
 */
void AQVReset(bool cold) {
    if (cold) {
        memset(&aqvMemory,0,sizeof(aqvMemory));
        AQVOutputMemory();
        memset(state.sprites,0,sizeof(state.sprites));
        for (int i = 0;i < 64;i++) _SetPalette(i,startPalette[i & 15]);
    }
    state.control = 0;
    state.scrollX = 0;state.scrollY = 0;
    spriteSelect = paletteSelect = 0;
    irqLine = irqMask = irqStatus = 0;
    changed = true;
}

// *******************************************************************************************
//
//                                          Ports
//
// *******************************************************************************************

/**
 * @return     The line as VLINE has it : 255 from line 255 on.
 */
static inline int _VLine(void) {
    return currentLine > 255 ? 255 : currentLine;
}

/**
 * @brief      Read a port.
 *
 * @param[in]  port  0-15, for $E0-$EF
 */
uint8_t AQVReadPort(int port) {
    const AQVSPRITE *s = &state.sprites[spriteSelect];
    switch (port) {
        case 0x0:   return state.control;                                           // VCTRL
        case 0x1:   return state.scrollX & 0xFF;                                    // VSCRX
        case 0x2:   return state.scrollX >> 8;
        case 0x3:   return state.scrollY;                                           // VSCRY
        case 0x4:   return spriteSelect;                                            // VSPRSEL
        case 0x5:   return s->x & 0xFF;                                             // VSPRX
        case 0x6:   return s->x >> 8;
        case 0x7:   return s->y;                                                    // VSPRY
        case 0x8:   return s->index;                                                // VSPRIDX
        case 0x9:   return s->attributes;                                           // VSPRATTR
        case 0xA:   return paletteSelect;                                           // VPALSEL
        case 0xB: {                                                                 // VPALDATA : green and blue, or red
            uint16_t colour = state.palette[paletteSelect >> 1];
            return (paletteSelect & 1) ? colour >> 8 : colour & 0xFF;
        }
        case 0xC:   return _VLine();                                                // VLINE
        case 0xD:   return irqLine;                                                 // VIRQLINE
        case 0xE:   return irqMask;                                                 // IRQMASK
        default:    return irqStatus;                                               // IRQSTAT
    }
}

/**
 * @brief      Write a port. ($EC is the DAC, which isn't the video's.)
 *
 * @param[in]  port  0-15, for $E0-$EF
 * @param[in]  data  The byte
 */
void AQVWritePort(int port,uint8_t data) {
    AQVSPRITE *s = &state.sprites[spriteSelect];
    switch (port) {
        case 0x0:   state.control = data;changed = true;break;
        case 0x1:   state.scrollX = (state.scrollX & 0x100) | data;changed = true;break;
        case 0x2:   state.scrollX = (state.scrollX & 0xFF) | ((data & 1) << 8);changed = true;break;
        case 0x3:   state.scrollY = data;changed = true;break;
        case 0x4:   spriteSelect = data & 0x3F;break;
        case 0x5:   s->x = (s->x & 0x100) | data;changed = true;break;
        case 0x6:   s->x = (s->x & 0xFF) | ((data & 1) << 8);changed = true;break;
        case 0x7:   s->y = data;changed = true;break;
        case 0x8:   s->index = data;changed = true;break;
        case 0x9:   s->attributes = data;changed = true;break;
        case 0xA:   paletteSelect = data & 0x7F;break;
        case 0xB: {
            uint16_t colour = state.palette[paletteSelect >> 1];
            if (paletteSelect & 1) colour = (colour & 0x0FF) | ((data & 15) << 8);
            else colour = (colour & 0xF00) | data;
            _SetPalette(paletteSelect >> 1,colour);
            break;
        }
        case 0xD:                                                                   // VIRQLINE : if it becomes the line
            if (irqLine != data && data == _VLine()) irqStatus |= IRQ_LINE;         // it is on now, that counts.
            irqLine = data;
            break;
        case 0xE:   irqMask = data & (IRQ_VBLANK | IRQ_LINE);break;
        case 0xF:   irqStatus &= ~data;break;                                       // Writing 1 clears.
    }
}

uint8_t AQVGetControl(void) { return state.control; }
int AQVGetLine(void) { return currentLine; }
bool AQVInPicture(void) { return currentLine >= PICTURE_TOP && currentLine < PICTURE_TOP + PICTURE_LINES; }
bool AQVIRQ(void) { return (irqStatus & irqMask) != 0; }

// *******************************************************************************************
//
//                                          Memory
//
// *******************************************************************************************

const uint8_t *AQVMemory(void) { return aqvMemory.ram; }
const uint8_t *AQVCharacterMemory(void) { return aqvMemory.characters; }

/**
 * @brief      What the Z80 sees at $3000 or $3400 of a bank with overlay. It changes when the
 *             page and 80 column bits of VCTRL do.
 *
 * @param[in]  half  0 for $3000-$33FF, 1 for $3400-$37FF
 *
 * @return     1K of memory
 */
const uint8_t *AQVTextWindow(int half) {
    bool page = (state.control & AQV_PAGE) != 0;
    if (state.control & AQV_80_COLUMNS) return (page ? aqvMemory.textColours : aqvMemory.text) + half * 1024;
    return (half ? aqvMemory.textColours : aqvMemory.text) + (page ? 1024 : 0);
}

/**
 * @brief      Write to the video, character or text RAM. The lines before this one are still drawn as
 *             it was.
 *
 * @param[in]  where  In one of the three above
 * @param[in]  data   The byte
 */
void KEEPINRAM(AQVWriteMemory)(const uint8_t *where,uint8_t data) {
    int offset = where - (const uint8_t *)&aqvMemory;
    if (*where == data) return;                                                     // No change
    ((uint8_t *)&aqvMemory)[offset] = data;
    AQVOutputWrite(offset,data);
}

/**
 * @brief      The text screen, as it is shown.
 *
 * @param      text     The characters, a row after another (up to 2000), or NULL
 * @param      colours  Their colours, or NULL
 * @param      columns  40 or 80
 * @param      rows     25
 */
void AQVGetText(uint8_t *text,uint8_t *colours,int *columns,int *rows) {
    *columns = state.columns80 ? 80 : 40;*rows = 25;
    int start = (!state.columns80 && (state.control & AQV_PAGE)) ? 1024 : 0;
    if (text != NULL) memcpy(text,aqvMemory.text + start,*columns * *rows);
    if (colours != NULL) memcpy(colours,aqvMemory.textColours + start,*columns * *rows);
}

// *******************************************************************************************
//
//                                          Lines
//
// *******************************************************************************************

/**
 * @brief      Start a line : count it, and set the interrupts that happen on it.
 *
 * @param[in]  line  0-262
 */
void KEEPINRAM(AQVStartLine)(int line) {
    int before = _VLine();
    currentLine = line;
    int now = _VLine();
    if (now != before && now == irqLine) irqStatus |= IRQ_LINE;
    if (line == AQV_VISIBLE) irqStatus |= IRQ_VBLANK;
    if (line == 0) {                                                                // 80 columns can only change in the
        bool columns80 = (state.control & AQV_80_COLUMNS) != 0;                     // vertical blank.
        if (columns80 != state.columns80) changed = true;
        state.columns80 = columns80;
    }
}

/**
 * @brief      Draw the line started, if it can be seen.
 */
void KEEPINRAM(AQVDrawLine)(void) {
    if (currentLine >= AQV_VISIBLE) return;
    AQVOutputLine(&state,changed,currentLine);
    changed = false;
}

/**
 * @brief      Choose the video timing : 704 x 480, which has a border at the sides, or 640 x
 *             480, which hasn't.
 */
void AQVSetWide(bool wide) {
    if (state.wide != wide) AQVRedrawAll();
    state.wide = wide;
    changed = true;
}

bool AQVIsWide(void) { return state.wide; }
