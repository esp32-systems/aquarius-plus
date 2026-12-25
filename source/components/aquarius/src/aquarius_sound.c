// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      aquarius_sound.c
//      Purpose :   The Aquarius+'s sound : two AYs, the DAC and the beeper.
//      Date :      23rd December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      The sound is made by the sound output's task (on the board, on core 1) when it wants
//      some, but the Z80 is on core 0, and runs a frame at a time, in a burst. So each write
//      is queued with the machine's time, and the sound is made about two frames behind,
//      doing each write when its time comes. Times are T-states at 3.58MHz, whatever the
//      Z80's speed is.
//
//      The registers are also kept here, for the Z80 to read, and in case the queue fills (if
//      nothing is playing it, or running flat out) : then the chips are just given them.
//

#include <string.h>
#include <sys/param.h>
#include "aquarius_module_local.h"
#include "ay8910_module.h"
#include "sound_module.h"
#ifndef MIN                                                                         // (Windows hasn't got it.)
#define MIN(a,b)        (((a) < (b)) ? (a) : (b))
#endif

#define FRAME_TIME      (59719)                                                     // T-states a frame
#define TICK_TIME       (16)                                                        // and a count of the AYs
#define DELAY           (FRAME_TIME * 3 / 2)                                        // How far behind it is at least,
#define MOST_DELAY      (FRAME_TIME * 4)                                            // and at most, before a block's worth.
#define TELL_TIME       (2048)                                                      // How often the sound is told the time
#define QUEUE_SIZE      (4096)                                                      // (A power of 2)

enum { TO_AY1 = 0,TO_AY2 = 16,TO_DAC = 32,TO_BEEPER = 33 };                         // What a write is to (+ the register)

typedef struct { uint32_t time;uint8_t to,data; } SOUNDWRITE;

static SOUNDWRITE queue[QUEUE_SIZE];
static uint32_t head = 0,tail = 0;                                                  // Counts, ever
static bool overflowed = false;                                                     // It filled : some are lost.
static uint32_t timeHere = 0;                                                       // The machine's time,
static uint32_t timeNow = 0;                                                        // and as the sound's side knows it
static uint32_t timeWritten = 0;                                                    // When the DAC or beeper last was

static uint8_t registers[2][16];                                                    // As the Z80 sees them
static uint8_t selected[2];
static uint8_t dac,beeper;
static uint8_t controllers[2] = { 0xFF,0xFF };                                      // On the first AY's ports : from the pads,
static uint8_t held[2] = { 0xFF,0xFF };                                             // and from control.py

static AYCHIP chips[2];                                                             // The sound's side : these are only
static int dacNow = 0,beeperNow = 0;                                                // used by its task.
static uint32_t position = 0;                                                       // Its time
static uint32_t positionFraction = 0;

#define GET(v)      __atomic_load_n(&(v),__ATOMIC_SEQ_CST)
#define SET(v,n)    __atomic_store_n(&(v),n,__ATOMIC_SEQ_CST)

// *******************************************************************************************
//
//                                      The Z80's side
//
// *******************************************************************************************

static void _Queue(uint8_t to,uint8_t data) {
    if (head - GET(tail) >= QUEUE_SIZE) { SET(overflowed,true);return; }
    queue[head % QUEUE_SIZE] = (SOUNDWRITE){ .time = timeHere,.to = to,.data = data };
    SET(head,head + 1);
}

/**
 * @brief      Silence, as after a reset.
 */
void AQSoundReset(void) {
    memset(registers,0,sizeof(registers));
    registers[0][7] = registers[1][7] = 0x3F;
    selected[0] = selected[1] = 0;
    dac = beeper = 0;
    for (int chip = 0;chip < 2;chip++) {
        for (int r = 0;r < 14;r++) _Queue(chip * 16 + r,registers[chip][r]);
    }
    _Queue(TO_DAC,0);_Queue(TO_BEEPER,0);
}

/**
 * @brief      Write an AY's data ($F6, $F8) or register number ($F7, $F9).
 */
void AQSoundWrite(int chip,bool number,uint8_t data) {
    if (number) { selected[chip] = data & 15;return; }
    int r = selected[chip];
    registers[chip][r] = data & AYRegisterMask(r);
    if (r < 14) _Queue(chip * 16 + r,data);
}

/**
 * @brief      Read an AY : the register selected, from either port. Its I/O ports are read
 *             when they are inputs : the first AY's are the hand controllers.
 */
uint8_t AQSoundRead(int chip) {
    int r = selected[chip];
    if (r >= 14 && !(registers[chip][7] & (0x40 << (r - 14)))) return chip == 0 ? controllers[r - 14] & held[r - 14] : 0;
    return registers[chip][r];
}

void AQSoundDAC(uint8_t data) {
    if (dac != data) { dac = data;timeWritten = timeHere;_Queue(TO_DAC,data); }
}

void AQSoundBeeper(bool on) {
    if (beeper != on) { beeper = on;timeWritten = timeHere;_Queue(TO_BEEPER,on); }
}

/**
 * @brief      The machine's time has gone on.
 *
 * @param[in]  cycles  T-states at 3.58MHz
 *             The sound is told every few lines, as that is slow, and it is over a frame behind.
 */
void KEEPINRAM(AQSoundAdvance)(int cycles) {
    timeHere += cycles;
    if (timeHere - timeNow >= TELL_TIME) SET(timeNow,timeHere);
}

/**
 * @return     true if the DAC or beeper has been used in the last two frames, so times need to
 *             be finer than a line.
 */
bool KEEPINRAM(AQSoundIsBusy)(void) { return timeWritten != 0 && timeHere - timeWritten < FRAME_TIME * 2; }

/**
 * @brief      What is on the hand controller ports.
 *
 * @param[in]  n     0 or 1
 * @param[in]  data  0 bits for what is pressed
 */
void AQSetController(int n,uint8_t data) { controllers[n & 1] = data; }
void AQHoldController(int n,uint8_t data) { held[n & 1] = data; }

// *******************************************************************************************
//
//                                      The sound's side
//
// *******************************************************************************************

/**
 * @brief      Do a write.
 */
static inline void _Do(uint8_t to,uint8_t data) {
    if (to < TO_DAC) AYWrite(&chips[to >> 4],to & 15,data);
    else if (to == TO_DAC) dacNow = data * 16;
    else beeperNow = data ? 1023 : 0;
}

/**
 * @brief      Make some sound (the sound output's source).
 *
 * @param      stereo  Pairs of samples
 * @param[in]  frames  How many pairs
 */
void KEEPINRAM(AQSoundRender)(int16_t *stereo,int frames) {
    static bool started = false;
    static int32_t steadyLeft = 0,steadyRight = 0;                                  // The average, x 4096
    int rate = SNDGetSampleFrequency();
    if (!started) { started = true;AYReset(&chips[0]);AYReset(&chips[1]);position = GET(timeNow) - DELAY; }

    int32_t block = (int32_t)((int64_t)frames * AQ_CLOCK / rate);                   // Keep the right time behind the
    int32_t behind = (int32_t)(GET(timeNow) - position) - block;                    // machine. (Only when writes are done
    if (behind < 0) position += behind;                                             // changes : the waves carry on.)
    if (behind > MOST_DELAY) position += behind - DELAY;

    if (GET(overflowed)) {                                                          // Writes were lost : the state as it is.
        SET(overflowed,false);
        SET(tail,GET(head));
        for (int i = 0;i < 28;i++) {
            int chip = i / 14,r = i % 14;
            if (r != 13 || registers[chip][13] != chips[chip].registers[13]) AYWrite(&chips[chip],r,registers[chip][r]);
        }
        _Do(TO_DAC,dac);_Do(TO_BEEPER,beeper);
    }
    uint32_t step = (uint32_t)(((uint64_t)AQ_CLOCK << 16) / TICK_TIME / rate);      // Counts a sample, 16.16
    while (frames-- > 0) {
        positionFraction += step;
        int ticks = positionFraction >> 16;
        positionFraction &= 0xFFFF;
        int32_t left = 0,right = 0;
        for (int t = ticks;t > 0;) {                                                // 4 or 5 counts, averaged
            int counts = t;
            if (tail != GET(head)) {
                int32_t wait = queue[tail % QUEUE_SIZE].time - position;            // Those before the next write,
                if (wait > TICK_TIME) counts = MIN(t,(wait - 1) / TICK_TIME);
                else {                                                              // or it is in this one.
                    _Do(queue[tail % QUEUE_SIZE].to,queue[tail % QUEUE_SIZE].data);
                    SET(tail,tail + 1);
                    continue;
                }
            }
            AYRun(&chips[0],counts,&left,&right);AYRun(&chips[1],counts,&left,&right);
            left += (dacNow + beeperNow) * counts;right += (dacNow + beeperNow) * counts;
            position += counts * TICK_TIME;t -= counts;
        }
        left = left * 2 / ticks;right = right * 2 / ticks;                          // Up to 30666.
        steadyLeft += left - (steadyLeft >> 12);                                    // It is all above 0, so take the average
        steadyRight += right - (steadyRight >> 12);                                 // off, as the real one's capacitors do.
        left -= steadyLeft >> 12;right -= steadyRight >> 12;
        *stereo++ = (left > 32767) ? 32767 : (left < -32768) ? -32768 : left;
        *stereo++ = (right > 32767) ? 32767 : (right < -32768) ? -32768 : right;
    }
}
