// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      aquarius_run.c
//      Purpose :   The Aquarius+ in real time : its speed, pausing, and what it is doing.
//      Date :      23rd December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#include "aquarius_module_local.h"
#include "aqvideo_module.h"
#include "commit.h"                                                                 // BUILD_COMMIT (made by the build)
#include "sound_module.h"
#ifdef CPU_DEBUGGER
#include "z80_debugger.h"
#endif

#define SEEN_US         (16000)                                                     // Faster than real, a frame is only
                                                                                    // drawn this often.
#define FRAME_USE_US    (15700)                                                     // Of its 16683, what unlimited turbo can use

static int speed = 1;                                                               // Times real speed, 0 for flat out
static bool paused = false;
static uint32_t framesLeft = 0;                                                     // Paused, but run these first.
static bool drawNext = false;                                                       // Whatever else, draw the next.
static uint64_t startTime = 0,framesSince = 0;                                      // Frame n is due at the start + n frames.
static AQSTATISTICS statistics;

/**
 * @brief      Start timing again from now, as the speed has changed or it was stopped.
 */
static void _StartAgain(void) {
    startTime = COMClockMicroseconds();framesSince = 0;
}

void AQSetSpeed(int times) {
    speed = (times < 0) ? 0 : (times > AQ_MAX_SPEED) ? AQ_MAX_SPEED : times;
    if (speed != 1) AQResetUnlimited();
    _StartAgain();
}

int AQGetRunSpeed(void) { return speed; }

void AQPause(bool on) {
    paused = on;framesLeft = 0;
    SNDMute(on);
    _StartAgain();
}

bool AQIsPaused(void) { return paused; }

/**
 * @brief      Run some frames, then pause.
 */
void AQRunFrames(uint32_t frames) {
    AQPause(true);
    framesLeft = frames;
}

uint32_t AQFramesLeft(void) { return framesLeft; }

/**
 * @brief      Draw the next frame, even if there isn't time (for a picture of it).
 */
void AQDrawNextFrame(void) { drawNext = true;AQVRedrawAll(); }

const char *AQBuildCommit(void) { return BUILD_COMMIT; }
const AQSTATISTICS *AQGetStatistics(void) { return &statistics; }

/**
 * @brief      Run a frame if it is time for one. Call it all the time.
 *
 * @return     true if it did.
 */
bool KEEPINRAM(AQUpdate)(void) {
    static uint64_t lastDrawn = 0;
    static bool wasFast = false;
    AQKeyboardUpdate();
    AQInputUpdate();
    if (paused && framesLeft == 0) return false;
    const bool isFast = speed == 1 && AQTapeIsFast();                               // Flat out while a tape loads
    if (wasFast && !isFast) _StartAgain();
    wasFast = isFast;
    const int runSpeed = isFast ? 0 : speed;
    const uint64_t frameTime = AQ_FRAME_NUMERATOR / AQ_FRAME_DIVISOR;
    uint64_t now = COMClockMicroseconds();
    bool draw = true;
    if (runSpeed != 0) {
        uint64_t due = startTime + framesSince * AQ_FRAME_NUMERATOR / (AQ_FRAME_DIVISOR * runSpeed);
        if (now < due) return false;
        if (now - due > frameTime * 10) { _StartAgain();due = now; }                // Far too late : start again from here.
        draw = now - due < frameTime;                                               // A frame late : don't draw this one, but
        if (now - lastDrawn >= 100000) draw = true;                                 // always show 10 a second.
    }
    if (runSpeed != 1) draw = now - lastDrawn >= SEEN_US;
    if (drawNext) { drawNext = false;draw = true; }
    #ifdef CPU_DEBUGGER
    static bool wasShowing = false;                                                 // The debugger's screen is on the display :
    bool showing = DBGIsShowing();                                                  // don't draw over it, and draw everything
    if (showing) draw = false;                                                      // when it goes.
    if (wasShowing && !showing) AQVRedrawAll();
    wasShowing = showing;
    #endif
    if (draw) {                                                                     // At other speeds count from when it was due,
        bool onTime = (runSpeed != 1 && now - lastDrawn < SEEN_US * 2);                // or long frames are shown too seldom.
        lastDrawn = onTime ? lastDrawn + SEEN_US : now;
        statistics.drawn++;
    }
    AQRunFrame(draw);
    framesSince++;
    statistics.frames++;
    int taken = COMClockMicroseconds() - now;
    statistics.busy += taken;
    if (runSpeed == 1) AQAdjustUnlimited(taken,FRAME_USE_US);
    if (framesLeft != 0) framesLeft--;
    return true;
}

/**
 * @brief      Count T-states run (the machine calls this).
 */
void KEEPINRAM(AQCountCycles)(int cycles) { statistics.cycles += cycles; }
