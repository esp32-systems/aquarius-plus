// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      aqvideo_output.c
//      Purpose :   The Aquarius+'s video : lines, to the display, on the board by core 1.
//      Date :      23rd December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      A line is made (aqvideo_render.c), and if it is not what is on the display already (a
//      hash of each is kept) it is scaled, 2 pixels to 3 across and 1 line to 3 down, and
//      copied to the frame buffer. All 240 lines fill the display's 720.
//
//      On the board a task on core 1 does all that, while core 0 carries on with the Z80. Core
//      0 queues each line with a copy of the registers (only made when they have changed). The
//      memory isn't copied, so a change to it may show up to LINES lines early.
//
//      Anything else that draws on the display gets it from DSPGetFrameBuffer(), which waits
//      for the lines queued here first (DSPSetWait()).
//

#include <string.h>
#include "aqvideo_module_local.h"

static uint32_t lineHash[AQV_VISIBLE];                                              // What is on the display.
static volatile bool redrawAll = false;                                             // Forget it.

//
//      4 pixels ($00RRGGBB) to the display's 3 bytes each (blue, green, red) : 3 whole words,
//      as a byte at a time is slow.
//
#define PACK4(p,a,b,c,d) { \
    uint32_t _b = (b),_c = (c); \
    (p)[0] = (a) | (_b << 24); \
    (p)[1] = (_b >> 8) | (_c << 16); \
    (p)[2] = (_c >> 16) | ((d) << 8); \
}

_Static_assert(AQV_VISIBLE * 3 == DSP_HEIGHT,"The lines fill the display");

/**
 * @brief      Draw a line, and copy it to the display if it has changed.
 *
 * @param[in]  s     The registers
 * @param[in]  line  0-239
 */
static void KEEPINRAM(_Output)(const AQVSTATE *s,int line) {
    static uint32_t pixels[LINE_WIDTH / 4];
    if (line == 0 && redrawAll) { redrawAll = false;memset(lineHash,0,sizeof(lineHash)); }
    int width = AQVRenderLine(s,line,(uint8_t *)pixels);
    uint32_t h1 = 2166136261u ^ width,h2 = 0x811C9DC5u ^ 0x5A5A;                    // FNV-1a, in two halves so that the
    for (int i = 0;i < width / 4;i += 2) {                                          // multiplies overlap,
        h1 = (h1 ^ pixels[i]) * 16777619u;h1 ^= h1 >> 15;
        h2 = (h2 ^ pixels[i+1]) * 16777619u;h2 ^= h2 >> 15;
    }
    for (int i = 0;i < 64;i += 2) {                                                 // and the colours the entries are.
        h1 = (h1 ^ s->colours[i]) * 16777619u;
        h2 = (h2 ^ s->colours[i+1]) * 16777619u;
    }
    uint32_t hash = (h1 ^ (h2 * 0x9E3779B1u)) | 1;                                  // (Never 0 : that is not known.)
    if (lineHash[line] == hash) return;
    lineHash[line] = hash;

    uint8_t *row = DSPRowBuffer();                                                  // Built here (internal RAM), then copied.
    int outWidth = width * 3 / 2,left = (DSP_WIDTH - outWidth) / 2;
    memset(row,0,left * DSP_BYTES_PER_PIXEL);
    memset(row + (left + outWidth) * DSP_BYTES_PER_PIXEL,0,(DSP_WIDTH - left - outWidth) * DSP_BYTES_PER_PIXEL);
    uint32_t *p = (uint32_t *)(row + left * DSP_BYTES_PER_PIXEL);
    const uint8_t *entry = (const uint8_t *)pixels;
    const uint32_t *colours = s->colours;
    for (int i = 0;i < width;i += 8) {                                              // 2 pixels to 3 : 8 to 12
        uint32_t c0 = colours[entry[0]],c1 = colours[entry[1]],c2 = colours[entry[2]],c3 = colours[entry[3]];
        uint32_t c4 = colours[entry[4]],c5 = colours[entry[5]],c6 = colours[entry[6]],c7 = colours[entry[7]];
        PACK4(p,c0,c0,c1,c2);
        PACK4(p + 3,c2,c3,c4,c4);
        PACK4(p + 6,c5,c6,c6,c7);
        entry += 8;p += 9;
    }
    DSPRowOutput(row,0,DSP_STRIDE,line * 3,3);
}

/**
 * @brief      Something else has drawn on the display : draw every line again.
 */
void AQVRedrawAll(void) {
    redrawAll = true;
}

#ifdef RUNTIME

// *******************************************************************************************
//
//                              On the PC : done at once
//
// *******************************************************************************************

void AQVOutputInitialise(void) {
}

void AQVOutputLine(const AQVSTATE *s,bool changed,int line) {
    _Output(s,line);
}

#else

// *******************************************************************************************
//
//                              On the board : by core 1
//
// *******************************************************************************************

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#define OUTPUT_CORE     (1)
#define OUTPUT_PRIORITY (3)                                                         // Below the sound's and USB's : they
                                                                                    // are short, and can't wait.
#define LINES           (16)                                                        // In the ring (a power of 2)
#define COPIES          (LINES + 2)                                                 // Of the registers : one for each line, the
                                                                                    // last one, and one being made
static AQVSTATE copies[COPIES];
static int lastCopy = 0;                                                            // The newest
static struct { const AQVSTATE *state;int line; } lines[LINES];
static uint32_t head = 0,tail = 0;                                                  // Lines queued, and done, ever.
static bool sleeping = false;                                                       // The task is waiting to be told.
static TaskHandle_t task = NULL;

#define GET(v)      __atomic_load_n(&(v),__ATOMIC_SEQ_CST)
#define SET(v,n)    __atomic_store_n(&(v),n,__ATOMIC_SEQ_CST)

static void KEEPINRAM(_OutputTask)(void *arg) {
    while (true) {
        while (GET(tail) != GET(head)) {
            int n = tail % LINES;
            _Output(lines[n].state,lines[n].line);
            SET(tail,tail + 1);
        }
        SET(sleeping,true);                                                         // None : sleep, unless one came just now
        if (GET(tail) == GET(head)) ulTaskNotifyTake(pdTRUE,portMAX_DELAY);         // (after this, core 0 sees sleeping).
        SET(sleeping,false);
    }
}

/**
 * @brief      Wait until all the lines have been output (the frame buffer is wanted).
 */
static void _WaitForLines(void) {
    while (GET(tail) != GET(head)) { }
}

/**
 * @brief      Start the task.
 */
void AQVOutputInitialise(void) {
    if (task != NULL) return;
    xTaskCreatePinnedToCore(_OutputTask,"video",4096,NULL,OUTPUT_PRIORITY,&task,OUTPUT_CORE);
    DSPSetWait(_WaitForLines);
}

/**
 * @brief      Queue a line : waits for room.
 *
 * @param[in]  s        The registers
 * @param[in]  changed  They have changed since the last line queued.
 * @param[in]  line     0-239
 */
void KEEPINRAM(AQVOutputLine)(const AQVSTATE *s,bool changed,int line) {
    while (head - GET(tail) == LINES) { }
    if (changed) {
        lastCopy = (lastCopy + 1) % COPIES;                                         // (No line queued has this one.)
        copies[lastCopy] = *s;
    }
    lines[head % LINES].state = &copies[lastCopy];
    lines[head % LINES].line = line;
    SET(head,head + 1);
    if (GET(sleeping)) xTaskNotifyGive(task);
}

#endif
