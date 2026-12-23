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
//      0 queues each line with a copy of the registers (only made when they have changed). Core 1
//      has its own copy of the memory, and what is written goes in the same queue, so it is changed
//      between the same two lines. Core 0 waits only if it is a whole frame ahead, or the queue is full.
//
//      Anything else that draws on the display gets it from DSPGetFrameBuffer(), which waits
//      for the lines queued here first (DSPSetWait()).
//

#include <string.h>
#include "aqvideo_module_local.h"

static uint32_t lineHash[AQV_VISIBLE];                                              // What is on the display.
static AQVLINETIMES times;                                                          // How long drawing takes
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

//
//      Time the making of a line, on the board.
//
#ifdef RUNTIME
#define RENDER_START()
#define RENDER_END()
#else
#include "esp_cpu.h"
#define RENDER_START()  uint32_t _start = esp_cpu_get_cycle_count()
#define RENDER_END()    times.making += esp_cpu_get_cycle_count() - _start
#endif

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
    RENDER_START();
    int width = AQVRenderLine(s,line,(uint8_t *)pixels);
    RENDER_END();
    bool isDouble = AQVIsDouble(s);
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
    int outWidth = isDouble ? width * 3 : width * 3 / 2,left = (DSP_WIDTH - outWidth) / 2;
    memset(row,0,left * DSP_BYTES_PER_PIXEL);
    memset(row + (left + outWidth) * DSP_BYTES_PER_PIXEL,0,(DSP_WIDTH - left - outWidth) * DSP_BYTES_PER_PIXEL);
    uint32_t *p = (uint32_t *)(row + left * DSP_BYTES_PER_PIXEL);
    const uint8_t *entry = (const uint8_t *)pixels;
    const uint32_t *colours = s->colours;
    if (isDouble) {                                                                 // Each is 3 of the display's.
        for (int i = 0;i < width;i += 4) {
            uint32_t c0 = colours[entry[0]],c1 = colours[entry[1]],c2 = colours[entry[2]],c3 = colours[entry[3]];
            PACK4(p,c0,c0,c0,c1);
            PACK4(p + 3,c1,c1,c2,c2);
            PACK4(p + 6,c2,c3,c3,c3);
            entry += 4;p += 9;
        }
    }
    for (int i = 0;i < width && !isDouble;i += 8) {                                 // 2 to 3 : 8 to 12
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

void AQVWaitForLines(void) {
}

void AQVOutputWrite(int offset,uint8_t data) {
}

void AQVOutputMemory(void) {
}

void AQVGetLineTimes(AQVLINETIMES *t) {
    *t = times;
}

#else

// *******************************************************************************************
//
//                              On the board : by core 1
//
// *******************************************************************************************

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_rom_sys.h"

#define OUTPUT_CORE     (1)
#define OUTPUT_PRIORITY (3)                                                         // Below the sound's and USB's : they
                                                                                    // are short, and can't wait.
#define QUEUE_SIZE      (4096)                                                      // (A power of 2)
#define PART_SIZE       (QUEUE_SIZE / 4)                                            // Core 1 is told about this many writes at once.
#define COPIES          (18)                                                        // Of the registers

AQVMEMORY aqvShown __attribute__((aligned(4)));

//
//      The queue has lines and writes. A write is where in the memory << 8, and the byte ; a line has
//      the top bit set, which copy of the registers << 8, and the line.
//
#define IS_LINE         (0x80000000)

static uint32_t queue[QUEUE_SIZE];
static uint32_t added = 0;                                                          // How many ever : core 0's own count,
static uint32_t limit = 0;                                                          // and when to call _Room()
static uint32_t head = 0,tail = 0;                                                  // Those core 1 can do, and has done
static AQVSTATE copies[COPIES];
static uint32_t copyUsed[COPIES];                                                   // The count after the last line with it
static int lastCopy = 0;                                                            // The newest
static uint32_t frameEnd = 0;                                                       // The count after the last frame
static bool sleeping = false;                                                       // The task is waiting to be told.
static TaskHandle_t task = NULL;

#define GET(v)      __atomic_load_n(&(v),__ATOMIC_SEQ_CST)
#define SET(v,n)    __atomic_store_n(&(v),n,__ATOMIC_SEQ_CST)

static void KEEPINRAM(_OutputTask)(void *arg) {
    while (true) {
        uint32_t done = tail,end;
        while ((end = GET(head)) != done) {
            while (done != end) {
                uint32_t what = queue[done++ % QUEUE_SIZE];
                if (!(what & IS_LINE)) { ((uint8_t *)&aqvShown)[what >> 8] = what;continue; }
                uint32_t start = esp_cpu_get_cycle_count();
                _Output(&copies[(what >> 8) & 0xFF],what & 0xFF);
                uint32_t cycles = esp_cpu_get_cycle_count() - start;
                times.cycles += cycles;times.lines++;
                if (cycles > times.slowest) times.slowest = cycles;
                SET(tail,done);
            }
            SET(tail,done);
        }
        SET(sleeping,true);                                                         // None : sleep, unless one came just now
        if (GET(tail) == GET(head)) ulTaskNotifyTake(pdTRUE,portMAX_DELAY);         // (after this, core 0 sees sleeping).
        SET(sleeping,false);
    }
}

/**
 * @brief      Let core 1 do what has been queued.
 */
static void KEEPINRAM(_Tell)(void) {
    SET(head,added);
    if (GET(sleeping)) xTaskNotifyGive(task);
}

/**
 * @brief      Tell core 1, and wait until it has done some.
 *
 * @param[in]  count  Up to this one
 */
static void KEEPINRAM(_WaitFor)(uint32_t count) {
    if ((int32_t)(GET(tail) - count) >= 0) return;
    _Tell();
    while ((int32_t)(GET(tail) - count) < 0) { }
}

/**
 * @brief      Add to the queue.
 */
static inline void _Add(uint32_t what) {
    if (added == limit) {                                                           // Every so often, tell core 1, and see
        _Tell();_WaitFor(added + PART_SIZE - QUEUE_SIZE);                           // there is room for as many again.
        limit = added + PART_SIZE;
    }
    queue[added++ % QUEUE_SIZE] = what;
}

void KEEPINRAM(AQVOutputWrite)(int offset,uint8_t data) { _Add((offset << 8) | data); }

/**
 * @brief      Wait until all the lines have been output : the frame buffer is wanted, or all the
 *             memory is about to change.
 */
void KEEPINRAM(AQVWaitForLines)(void) { _WaitFor(added); }

void AQVOutputMemory(void) {
    AQVWaitForLines();
    memcpy(&aqvShown,&aqvMemory,sizeof(aqvShown));
}

/**
 * @brief      How long lines have taken since the last time this was called. (The slowest may
 *             have been interrupted, by the sound or USB.)
 */
void AQVGetLineTimes(AQVLINETIMES *t) {
    *t = times;t->cyclesPerUs = esp_rom_get_cpu_ticks_per_us();
    memset(&times,0,sizeof(times));                                                 // (May lose a line : it doesn't matter.)
}

/**
 * @brief      Start the task.
 */
void AQVOutputInitialise(void) {
    if (task != NULL) return;
    xTaskCreatePinnedToCore(_OutputTask,"video",4096,NULL,OUTPUT_PRIORITY,&task,OUTPUT_CORE);
    DSPSetWait(AQVWaitForLines);
}

/**
 * @brief      Queue a line : waits for room.
 *
 * @param[in]  s        The registers
 * @param[in]  changed  They have changed since the last line queued.
 * @param[in]  line     0-239
 */
void KEEPINRAM(AQVOutputLine)(const AQVSTATE *s,bool changed,int line) {
    if (line == 0) { _WaitFor(frameEnd);frameEnd = added; }                         // Never more than a frame behind
    if (changed) {
        lastCopy = (lastCopy + 1) % COPIES;
        _WaitFor(copyUsed[lastCopy]);                                               // Until no line queued has this one
        copies[lastCopy] = *s;
    }
    _Add(IS_LINE | (lastCopy << 8) | line);
    copyUsed[lastCopy] = added;
    _Tell();
}

#endif
