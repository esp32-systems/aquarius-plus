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

static uint8_t graphics[512] __attribute__((aligned(4)));
                                                                                     // As wide as a sprite's X can be

static const uint32_t fourPixels[16] = {                                            // 4 bits, to 4 bytes of $FF or $00 (the
    0x00000000,0xFF000000,0x00FF0000,0xFFFF0000,0x0000FF00,0xFF00FF00,0x00FFFF00,0xFFFFFF00,   // left pixel is the
    0x000000FF,0xFF0000FF,0x00FF00FF,0xFFFF00FF,0x0000FFFF,0xFF00FFFF,0x00FFFFFF,0xFFFFFFFF    // top bit, and the
};                                                                                  // first byte).

// *******************************************************************************************
//
//                                          Text
//
// *******************************************************************************************

/**
 * @brief      Draw characters.
 *
 * @param      out      Where they go, 8 bytes each (a multiple of 4)
 * @param[in]  address  The first in the text RAM
 * @param[in]  step     1, or 0 to draw the same one again and again (the border)
 * @param[in]  count    How many
 * @param[in]  row      Which of its 8 rows
 */
static void KEEPINRAM(_Characters)(uint8_t *out,int address,int step,int count,int row) {
    uint32_t *p = (uint32_t *)out;
    while (count-- > 0) {
        uint8_t colour = aqvShown.textColours[address];
        uint8_t bits = aqvShown.characters[aqvShown.text[address] * 8 + row];
        uint32_t paper = (colour & 15) * 0x01010101,mix = (colour >> 4) * 0x01010101 ^ paper;
        p[0] = paper ^ (mix & fourPixels[bits >> 4]);                               // (Ink where the mask is set)
        p[1] = paper ^ (mix & fourPixels[bits & 15]);
        p += 2;address += step;
    }
}

// *******************************************************************************************
//
//                                          Graphics
//
// *******************************************************************************************

//
//      These work on 4 pixels, a byte each, at once. ONES() is 1 in each byte whose colour (the
//      low 4 bits) isn't 0 ; times 255, it is a mask.
//
#define ONES(w)     (((((w) & 0x0F0F0F0F) + 0x0F0F0F0F) >> 4) & 0x01010101)
#define MASK(w)     (ONES(w) * 255)

/**
 * @brief      2 bytes of a pattern, to 4 pixels.
 */
static inline uint32_t _Four(uint32_t two) {
    two = (two | (two << 8)) & 0x00FF00FF;
    return ((two >> 4) & 0x000F000F) | ((two & 0x000F000F) << 8);
}

/**
 * @brief      2 pixels, to 4 : each twice as wide.
 */
static inline uint32_t _Double(uint32_t two) {
    two = (two | (two << 8)) & 0x00FF00FF;
    return two | (two << 8);
}

/**
 * @brief      4 pixels of text, and 4 of graphics, together : the graphics show where the text
 *             is colour 0 if it is in front, or where they aren't if it is behind.
 */
static inline uint32_t _Mix(uint32_t text,uint32_t graphics,bool textFront) {
    uint32_t mask = textFront ? ~MASK(text) : MASK(graphics);
    return (text & ~mask) | (graphics & mask);
}

/**
 * @brief      8 pixels of a tile or sprite.
 *
 * @param      out       Where they go, two words
 * @param[in]  pattern   The 4 bytes of this row of the tile
 * @param[in]  flip      Right to left
 * @param[in]  palette   The palette, shifted to bits 4-5
 * @param[in]  priority  In front of sprites, where it isn't colour 0
 */
static inline void _Tile(uint32_t *out,uint32_t pattern,bool flip,int palette,bool priority) {
    if (flip) {                                                                     // The bytes backwards, then the halves
        pattern = __builtin_bswap32(pattern);                                       // of each.
        pattern = ((pattern >> 4) & 0x0F0F0F0F) | ((pattern & 0x0F0F0F0F) << 4);
    }
    uint32_t left = _Four(pattern & 0xFFFF),right = _Four(pattern >> 16);
    if (priority) { left |= ONES(left) * PRIORITY;right |= ONES(right) * PRIORITY; }
    out[0] = left | palette * 0x01010101;
    out[1] = right | palette * 0x01010101;
}

/**
 * @brief      The tilemap. With no graphics chosen the FPGA still reads it, and shows colour 0
 *             of each tile's palette, not scrolled by less than a tile.
 */
static void KEEPINRAM(_Tilemap)(const AQVSTATE *s,int y,bool blank) {
    uint8_t row = y + s->scrollY;
    const uint8_t *map = aqvShown.ram + (row >> 3) * 128;                                 // 64 entries of 2 bytes
    int column = s->scrollX >> 3;
    static uint32_t line[41 * 2];                                                   // (Tiles can be partly off each side.)
    uint32_t *out = line;
    for (int i = 0;i < 41;i++) {
        const uint8_t *entry = map + ((column + i) & 63) * 2;
        int palette = entry[1] & 0x30;
        if (blank) {
            out[0] = out[1] = palette * 0x01010101;
        } else {
            int tileRow = (entry[1] & 4) ? ~row & 7 : row & 7;                      // Flipped top to bottom
            const uint32_t *pattern = (const uint32_t *)(aqvShown.ram + (entry[0] | ((entry[1] & 1) << 8)) * 32);
            _Tile(out,pattern[tileRow],(entry[1] & 2) != 0,palette,(entry[1] & 0x40) != 0);
        }
        out += 2;
    }
    memcpy(graphics,(uint8_t *)line + (blank ? 0 : (s->scrollX & 7)),GRAPHICS_WIDTH);
}

/**
 * @brief      The 320 x 200 bitmap, 1 bit a pixel, with an ink and paper for each 8 x 8.
 */
static void KEEPINRAM(_Bitmap1)(int y) {
    const uint8_t *bits = aqvShown.ram + y * 40,*colours = aqvShown.ram + 0x2000 + (y >> 3) * 40;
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
    const uint8_t *data = aqvShown.ram + y * 80;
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
        uint32_t pattern = ((const uint32_t *)aqvShown.ram)[index * 8 + (row & 7)];
        if (pattern == 0) continue;                                                 // Nothing on this row
        int x = sprite->x;
        if (x >= GRAPHICS_WIDTH && x <= 512 - 8) continue;                          // Off the right
        uint32_t pixels[2];
        bool priority = (attributes & SPR_PRIORITY) != 0;
        _Tile(pixels,pattern,(attributes & SPR_HFLIP) != 0,SPR_PALETTE(attributes) << 4,priority);
        int shift = (x & 3) * 8;                                                    // To whole words : 3, if X isn't a
        uint32_t words[3] = { pixels[0] << shift,pixels[1] << shift,0 };            // multiple of 4. (Colour 0 comes in at
        if (shift != 0) {                                                           // the ends, which isn't drawn.)
            words[1] |= pixels[0] >> (32 - shift);
            words[2] = pixels[1] >> (32 - shift);
        }
        for (int i = 0;i < 3;i++) {
            uint32_t *under = (uint32_t *)graphics + (((x >> 2) + i) & 127);
            uint32_t mask = MASK(words[i]);
            if (!priority) mask &= ~(((*under / PRIORITY) & 0x01010101) * 255);
            *under = (*under & ~mask) | (words[i] & mask);
        }
    }
}

// *******************************************************************************************
//
//                                      The whole line
//
// *******************************************************************************************

/**
 * @brief      Make a line of the display, as palette entries. In 80 columns it is 640 wide (704
 *             with side borders). If not everything on it is two pixels wide, so it is made
 *             320 (352) wide, and AQVIsDouble() says so.
 *
 * @param[in]  s     The registers
 * @param[in]  line  0-239
 * @param      out   LINE_WIDTH bytes, 4 byte aligned
 *
 * @return     The width made
 */
int KEEPINRAM(AQVRenderLine)(const AQVSTATE *s,int line,uint8_t *out) {
    bool text = (s->control & AQV_TEXT) != 0;
    bool c80 = AQVIsDouble(s) == false;
    int columns = c80 ? 80 : 40;
    int side = s->wide ? columns / 20 : 0;                                          // Characters in each side border
    int width = (columns + side * 2) * 8;
    int page = (!c80 && (s->control & AQV_PAGE)) ? 1024 : 0;
    int border = page + ((s->control & AQV_REMAP_BORDER) ? (c80 ? 0x7FF : 0x3FF) : 0);
    int y = line - PICTURE_TOP;

    if (y < 0 || y >= PICTURE_LINES) {                                              // The border : its character, or
        if (text) _Characters(out,border,0,width / 8,line & 7);                     // colour 0
        else memset(out,0,width);
        return width;
    }
    if (side != 0) {
        uint8_t *right = out + (side + columns) * 8;
        if (text) { _Characters(out,border,0,side,line & 7);_Characters(right,border,0,side,line & 7); }
        else { memset(out,0,side * 8);memset(right,0,side * 8); }
        out += side * 8;
    }

    if (text) _Characters(out,page + (y >> 3) * columns,1,columns,y & 7);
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

    const uint32_t *from = (const uint32_t *)graphics;                              // A word is 4 pixels.
    uint32_t *to = (uint32_t *)out;
    for (int i = 0;i < GRAPHICS_WIDTH / 4;i++) {
        uint32_t four = *from++ & (ENTRY * 0x01010101);
        if (!text) {
            *to++ = four;
        } else if (!c80) {
            *to = _Mix(*to,four,textFront);to++;
        } else {                                                                    // Each is 2 of the text's.
            *to = _Mix(*to,_Double(four & 0xFFFF),textFront);to++;
            *to = _Mix(*to,_Double(four >> 16),textFront);to++;
        }
    }
    return width;
}
