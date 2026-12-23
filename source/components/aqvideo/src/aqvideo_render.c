// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      aqvideo_render.c
//      Purpose :   The Aquarius+'s video : what is on a line.
//      Date :      23rd December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      A line is made as palette entries, 0-63, a byte each. The graphics (tiles or a bitmap,
//      then sprites) are 320 pixels, the text 640, and they are put together as the FPGA does.
//

#include <string.h>
#include "aqvideo_module_local.h"

#define GRAPHICS_WIDTH  (320)
#define PRIORITY        (0x40)                                                      // In the graphics line : in front of sprites
#define ENTRY           (0x3F)

static uint8_t graphics[512];                                                       // As wide as a sprite's X can be

static const uint32_t fourPixels[16] = {                                            // 4 bits, to 4 bytes of $FF or $00 (the
    0x00000000,0xFF000000,0x00FF0000,0xFFFF0000,0x0000FF00,0xFF00FF00,0x00FFFF00,0xFFFFFF00,   // left pixel is the
    0x000000FF,0xFF0000FF,0x00FF00FF,0xFFFF00FF,0x0000FFFF,0xFF00FFFF,0x00FFFFFF,0xFFFFFFFF    // top bit, and the
};                                                                                  // first byte).
static const uint32_t twoPixels[4] = { 0x00000000,0xFFFF0000,0x0000FFFF,0xFFFFFFFF }; // 2 bits, each to two bytes

// *******************************************************************************************
//
//                                          Text
//
// *******************************************************************************************

/**
 * @brief      Draw characters.
 *
 * @param      out        Where they go, 8 bytes each in 80 columns, 16 in 40 (a multiple of 4)
 * @param[in]  address    The first in the text RAM
 * @param[in]  step       1, or 0 to draw the same one again and again (the border)
 * @param[in]  count      How many
 * @param[in]  row        Which of its 8 rows
 * @param[in]  columns80  80 columns
 */
static void KEEPINRAM(_Characters)(uint8_t *out,int address,int step,int count,int row,bool columns80) {
    uint32_t *p = (uint32_t *)out;
    while (count-- > 0) {
        uint8_t colour = aqvTextColours[address];
        uint8_t bits = aqvCharacters[aqvText[address] * 8 + row];
        uint32_t ink = (colour >> 4) * 0x01010101,paper = (colour & 15) * 0x01010101;
        uint32_t mix = ink ^ paper;                                                 // (paper ^ (mix & mask) is ink where the
        if (columns80) {                                                            // mask is set.)
            p[0] = paper ^ (mix & fourPixels[bits >> 4]);
            p[1] = paper ^ (mix & fourPixels[bits & 15]);
            p += 2;
        } else {
            p[0] = paper ^ (mix & twoPixels[bits >> 6]);
            p[1] = paper ^ (mix & twoPixels[(bits >> 4) & 3]);
            p[2] = paper ^ (mix & twoPixels[(bits >> 2) & 3]);
            p[3] = paper ^ (mix & twoPixels[bits & 3]);
            p += 4;
        }
        address += step;
    }
}

// *******************************************************************************************
//
//                                          Graphics
//
// *******************************************************************************************

/**
 * @brief      8 pixels of a tile, into the graphics line.
 *
 * @param      out       Where they go
 * @param[in]  pattern   The 4 bytes of this row of the tile
 * @param[in]  flip      Right to left
 * @param[in]  palette   The palette, shifted to bits 4-5
 * @param[in]  priority  In front of sprites, where it isn't colour 0
 */
static inline void _Tile(uint8_t *out,const uint8_t *pattern,bool flip,int palette,bool priority) {
    if (!flip) {
        for (int i = 0;i < 4;i++) {
            out[i*2] = palette | (pattern[i] >> 4);out[i*2+1] = palette | (pattern[i] & 15);
        }
    } else {
        for (int i = 0;i < 4;i++) {
            out[i*2] = palette | (pattern[3-i] & 15);out[i*2+1] = palette | (pattern[3-i] >> 4);
        }
    }
    if (priority) {
        for (int i = 0;i < 8;i++) if (out[i] & 15) out[i] |= PRIORITY;
    }
}

/**
 * @brief      The tilemap. With no graphics chosen the FPGA still reads it, and shows colour 0
 *             of each tile's palette, not scrolled by less than a tile.
 */
static void KEEPINRAM(_Tilemap)(const AQVSTATE *s,int y,bool blank) {
    static const uint8_t nothing[4] = { 0,0,0,0 };
    uint8_t row = y + s->scrollY;
    const uint8_t *map = aqvRAM + (row >> 3) * 128;                                 // 64 entries of 2 bytes
    int column = s->scrollX >> 3;
    static uint8_t line[8 + GRAPHICS_WIDTH + 8];                                    // (A tile can be partly off either side.)
    uint8_t *out = line + 8 - (blank ? 0 : (s->scrollX & 7));
    for (int i = 0;i < 41;i++) {
        const uint8_t *entry = map + ((column + i) & 63) * 2;
        int palette = entry[1] & 0x30;
        if (blank) {
            memset(out,palette,8);
        } else {
            int tileRow = (entry[1] & 4) ? ~row & 7 : row & 7;                      // Flipped top to bottom
            const uint8_t *pattern = aqvRAM + (entry[0] | ((entry[1] & 1) << 8)) * 32 + tileRow * 4;
            _Tile(out,pattern,(entry[1] & 2) != 0,palette,(entry[1] & 0x40) != 0);
        }
        out += 8;
    }
    memcpy(graphics,line + 8,GRAPHICS_WIDTH);
}

/**
 * @brief      The 320 x 200 bitmap, 1 bit a pixel, with an ink and paper for each 8 x 8.
 */
static void KEEPINRAM(_Bitmap1)(int y) {
    const uint8_t *bits = aqvRAM + y * 40,*colours = aqvRAM + 0x2000 + (y >> 3) * 40;
    uint32_t *p = (uint32_t *)graphics;
    for (int i = 0;i < 40;i++) {
        uint32_t ink = (0x10 | (colours[i] >> 4)) * 0x01010101,paper = (0x10 | (colours[i] & 15)) * 0x01010101;
        uint32_t mix = ink ^ paper;
        *p++ = paper ^ (mix & fourPixels[bits[i] >> 4]);
        *p++ = paper ^ (mix & fourPixels[bits[i] & 15]);
    }
}

/**
 * @brief      The 160 x 200 bitmap, 4 bits a pixel, each two wide.
 */
static void KEEPINRAM(_Bitmap4)(int y) {
    const uint8_t *data = aqvRAM + y * 80;
    uint32_t *p = (uint32_t *)graphics;
    for (int i = 0;i < 80;i++) *p++ = 0x10101010 | (data[i] >> 4) * 0x00000101 | (data[i] & 15) * 0x01010000;
}

/**
 * @brief      The sprites on a line, from 0 to 63, later ones over earlier. A sprite with no
 *             priority is behind a pixel which has it.
 */
static void KEEPINRAM(_Sprites)(const AQVSTATE *s,int y) {
    for (int n = 0;n < 64;n++) {
        const AQVSPRITE *sprite = &s->sprites[n];
        uint8_t attributes = sprite->attributes;
        if (!(attributes & SPR_ENABLE)) continue;
        int height = (attributes & SPR_16HIGH) ? 15 : 7;
        uint8_t row = y - sprite->y;                                                // (Wraps : partly off the top.)
        if (row > height) continue;
        if (attributes & SPR_VFLIP) row = height - row;
        int index = sprite->index | ((attributes & SPR_INDEX8) << 8);
        if (row & 8) index ^= 1;                                                    // The bottom half of a 16 high one
        const uint8_t *pattern = aqvRAM + index * 32 + (row & 7) * 4;
        uint32_t all;
        memcpy(&all,pattern,4);
        if (all == 0) continue;                                                     // Nothing on this row
        int x = sprite->x;
        if (x >= GRAPHICS_WIDTH && x <= 512 - 8) continue;                          // Off the right
        uint8_t pixels[8];
        bool priority = (attributes & SPR_PRIORITY) != 0;
        _Tile(pixels,pattern,(attributes & SPR_HFLIP) != 0,SPR_PALETTE(attributes) << 4,priority);
        for (int i = 0;i < 8;i++) {
            uint8_t *under = &graphics[(x + i) & 511];
            if ((pixels[i] & 15) != 0 && (priority || !(*under & PRIORITY))) *under = pixels[i];
        }
    }
}

// *******************************************************************************************
//
//                                      The whole line
//
// *******************************************************************************************

/**
 * @brief      Make a line of the display, as palette entries.
 *
 * @param[in]  s     The registers
 * @param[in]  line  0-239
 * @param      out   LINE_WIDTH bytes, 4 byte aligned
 *
 * @return     Its width : 640, or 704 with side borders.
 */
int KEEPINRAM(AQVRenderLine)(const AQVSTATE *s,int line,uint8_t *out) {
    bool text = (s->control & AQV_TEXT) != 0;
    bool c80 = s->columns80;
    int page = (!c80 && (s->control & AQV_PAGE)) ? 1024 : 0;
    int width = s->wide ? LINE_WIDTH : PICTURE_WIDTH;
    int cell = c80 ? 8 : 16;                                                        // A character's width
    int border = page + ((s->control & AQV_REMAP_BORDER) ? (c80 ? 0x7FF : 0x3FF) : 0);
    int y = line - PICTURE_TOP;
    bool inPicture = y >= 0 && y < PICTURE_LINES;

    if (!inPicture || s->wide) {                                                    // The border : its character, or
        if (!text) memset(out,0,width);                                             // colour 0.
        else if (!inPicture) _Characters(out,border,0,width / cell,line & 7,c80);
        else {
            _Characters(out,border,0,BORDER_WIDTH / cell,line & 7,c80);
            _Characters(out + BORDER_WIDTH + PICTURE_WIDTH,border,0,BORDER_WIDTH / cell,line & 7,c80);
        }
        if (!inPicture) return width;
    }
    if (s->wide) out += BORDER_WIDTH;

    if (text) _Characters(out,page + (y >> 3) * (c80 ? 80 : 40),1,c80 ? 80 : 40,y & 7,c80);
    int mode = (s->control & AQV_GRAPHICS) >> 1;
    bool sprites = (s->control & AQV_SPRITES) != 0;
    bool textFront = (s->control & AQV_TEXT_FRONT) != 0;
    if (text && !textFront && mode == 0 && !sprites) return width;                  // Only text can show.

    switch (mode) {
        case 2:     _Bitmap1(y);break;
        case 3:     _Bitmap4(y);break;
        default:    _Tilemap(s,y,mode == 0);break;
    }
    if (sprites) _Sprites(s,y);

    if (!text) {                                                                    // Only graphics
        for (int x = 0;x < GRAPHICS_WIDTH;x++) out[x*2] = out[x*2+1] = graphics[x] & ENTRY;
    } else if (!textFront) {                                                        // Graphics in front of the text, but
        for (int x = 0;x < GRAPHICS_WIDTH;x++) {                                    // for colour 0
            if (graphics[x] & 15) out[x*2] = out[x*2+1] = graphics[x] & ENTRY;
        }
    } else {                                                                        // The text in front, but for colour 0
        for (int x = 0;x < GRAPHICS_WIDTH;x++) {
            if (out[x*2] == 0) out[x*2] = graphics[x] & ENTRY;
            if (out[x*2+1] == 0) out[x*2+1] = graphics[x] & ENTRY;
        }
    }
    return width;
}
