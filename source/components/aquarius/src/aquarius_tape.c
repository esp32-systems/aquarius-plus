// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      aquarius_tape.c
//      Purpose :   The cassette, on port $FC : .caq files, which CLOAD reads and CSAVE writes.
//      Date :      26th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      A .caq file is the bytes as they are on the tape : for a program 12 of $FF, a 0, its name (6), 12 of $FF
//      and a 0 again, the program, and 15 zeros. On the tape a byte is a 0, its bits from the top one, and two
//      1s. A bit is two whole waves, low then high : each half is 1050 T-states for a 1, and 2075 for a 0.
//
//      Nothing tells a real recorder to start or stop. Here the tape moves only while the port is being read,
//      so none of it is missed between two programs, and it goes back to the start when it gets to the end.
//
//      Its time is in the Z80's T-states, not in seconds : it loads at any speed, where a real one only does
//      at the speed it was saved at.
//

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "aquarius_module_local.h"
#include "storage_module.h"
#include "z80_module.h"

#define TAPE_MAX        (0x40000)                                                   // A file's most
#define ROOM            (0x4000)                                                    // It is made this much bigger at a time
#define HALF_ONE        (1050)
#define HALF_ZERO       (2075)
#define BYTE_BITS       (11)                                                        // With the start bit and stop bits
#define HALVES          (4)                                                         // In a bit
#define TAIL            (16)                                                        // Zeros after the end of a file, if it has none
#define STOPPED         (20000)                                                     // Longer than this without a read : it isn't moving
#define FAST_FOR        (400000)                                                    // but flat out goes on for this long
#define LEADER          (8)                                                         // $FFs before a recording is believed
#define LEADER_BYTES    (12)                                                        // and as they are in a file
#define LAST_HALF       (20000)                                                     // The most that a byte's last half can be
#define RECORDING_ENDS  (3580000)                                                   // A second with nothing written

static uint8_t *tape = NULL;                                                        // The file
static int size = 0,room = 0;
static char tapeName[FS_MAXFILENAMESIZE+1] = "";
static bool isFast = true;

static int position = 0,bit = 0,half = 0;                                           // Where it is : byte, bit and half of one
static int left = 0;                                                                // T-states until the next half
static uint64_t lastRead = 0;
static bool wasRead = false;

static uint64_t lastWritten = 0;                                                    // The recording
static uint32_t halves = 0;                                                         // Long ones, as bits, in this bit
static int halfCount = 0,bitCount = 0,leader = 0;
static uint16_t byteBits = 0;
static bool lastLevel = true,recording = false,changed = false;

static uint64_t _Now(void) { return z80.totalCycles + z80.elapsed; }                // (While the Z80 is running.)

// *******************************************************************************************
//
//                                         The file
//
// *******************************************************************************************

static bool _Add(uint8_t data) {
    if (size == room) {
        uint8_t *bigger = (room < TAPE_MAX) ? realloc(tape,room + ROOM) : NULL;
        if (bigger == NULL) return false;
        tape = bigger;room += ROOM;
    }
    tape[size++] = data;
    return true;
}

static void _Rewind(void) { position = bit = half = 0;left = 0; }

/**
 * @brief      Put a tape in, from the storage, or take it out.
 *
 * @param[in]  name  The file, or NULL for none
 *
 * @return     NULL, or why it can't be.
 */
const char *AQLoadTape(const char *name) {
    free(tape);tape = NULL;
    size = room = 0;tapeName[0] = '\0';
    recording = changed = false;leader = 0;
    _Rewind();
    if (name == NULL) return NULL;
    FSOBJECTINFO info;
    if (FSStatus((char *)name,&info) != 0 || info.isDirectory) return "It can't be read";
    if (info.size == 0 || info.size > TAPE_MAX) return "It isn't a tape (256K at most)";
    tape = malloc(info.size);
    if (tape == NULL) return "There is no memory for it";
    int32_t h = FSOpenMode((char *)name,FSMODE_READ);
    bool ok = h >= 0 && FSRead(h,tape,info.size) == (int32_t)info.size;
    if (h >= 0) FSClose(h);
    if (!ok) { free(tape);tape = NULL;return "It can't be read"; }
    size = room = info.size;
    snprintf(tapeName,sizeof(tapeName),"%s",name);
    return NULL;
}

const char *AQGetTapeName(void) {
    const char *slash = strrchr(tapeName,'/');
    return slash == NULL ? tapeName : slash + 1;
}

void AQRewindTape(void) { _Rewind(); }
int AQGetTapePercent(void) { return size == 0 ? 0 : (position >= size) ? 100 : position * 100 / size; }
void AQSetTapeFast(bool fast) { isFast = fast; }
bool AQGetTapeFast(void) { return isFast; }

/**
 * @brief      Choose a file for a recording when no tape is in : its program's name, with a number if there is one.
 */
static void _NameIt(int start) {
    char name[8] = "";
    FSOBJECTINFO info;
    int length = 0;
    for (int i = 0;i < 6 && start + LEADER_BYTES + 1 + i < size;i++) {
        const uint8_t c = tape[start + LEADER_BYTES + 1 + i];
        if ((c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || c == '-' || c == '_') name[length++] = c;
    }
    name[length] = '\0';
    const char *directory = (FSStatus("/software/aquarius-plus",&info) == 0 && info.isDirectory) ? "/software/aquarius-plus" : "";
    snprintf(tapeName,sizeof(tapeName),"%s/%s.caq",directory,length == 0 ? "tape" : name);
    for (int n = 2;n < 1000 && FSStatus(tapeName,&info) == 0;n++) {
        snprintf(tapeName,sizeof(tapeName),"%s/%s-%d.caq",directory,length == 0 ? "tape" : name,n);
    }
}

/**
 * @brief      Call it each frame : a recording is written to its file a second after it ends.
 */
void AQTapeUpdate(void) {
    if (!changed || z80.totalCycles - lastWritten < RECORDING_ENDS) return;
    changed = recording = false;leader = 0;halfCount = bitCount = 0;
    if (tapeName[0] == '\0') _NameIt(0);
    int32_t h = STGIsAvailable() ? FSOpenMode(tapeName,FSMODE_WRITE | FSMODE_CREATE) : -1;
    bool ok = h >= 0 && FSWrite(h,tape,size) == size;
    if (h >= 0) ok = FSClose(h) >= 0 && ok;
    if (ok) LOG("The tape is %s",tapeName); else LOG("The tape can't be written : %s",tapeName);
}

// *******************************************************************************************
//
//                                         Playing
//
// *******************************************************************************************

/**
 * @brief      How long this half is, from the byte that is here.
 */
static int _Half(void) {
    const uint8_t data = (position < size) ? tape[position] : 0;                    // (Zeros after the end)
    const bool one = (bit == 0) ? false : (bit > 8) ? true : (data >> (8 - bit)) & 1;
    return one ? HALF_ONE : HALF_ZERO;
}

/**
 * @brief      Read the port.
 *
 * @return     What the tape is now. With none it is always 1.
 */
int AQTapeRead(void) {
    if (size == 0) return 1;
    const uint64_t now = _Now(),passed = now - lastRead;
    lastRead = now;
    if (left <= 0) left = _Half();
    if (wasRead && passed < STOPPED) {
        left -= (int)passed;
        while (left <= 0) {
            if (++half == HALVES) {
                half = 0;
                if (++bit == BYTE_BITS) { bit = 0;if (++position >= size + TAIL) position = 0; }
            }
            left += _Half();
        }
    }
    wasRead = true;
    return half & 1;
}

/**
 * @brief      Is it being read, and to be run flat out ?
 */
bool AQTapeIsFast(void) { return isFast && wasRead && size != 0 && z80.totalCycles - lastRead < FAST_FOR; }

// *******************************************************************************************
//
//                                         Recording
//
// *******************************************************************************************

/**
 * @brief      A byte has come, or something that isn't one (-1).
 */
static void _Byte(int data) {
    if (recording) {
        if (data >= 0 && _Add(data)) changed = true;
        return;
    }
    if (data == 0 && leader >= LEADER) {                                            // The leader's end : it is a recording.
        recording = true;
        for (int i = 0;i < LEADER_BYTES;i++) _Add(0xFF);
        if (_Add(0)) changed = true;
    }
    leader = (data == 0xFF) ? leader + 1 : 0;
}

/**
 * @brief      The port has been written. Each write starts a half, so says how long the one before was. The
 *             beeper is on this port too, so nothing counts until there has been a leader.
 */
void AQTapeWrite(bool level) {
    const uint64_t now = _Now(),passed = now - lastWritten;
    lastWritten = now;
    const bool same = level == lastLevel;
    lastLevel = level;
    if (same || passed > LAST_HALF) {                                               // Not a wave : perhaps one starts here.
        halfCount = bitCount = 0;halves = 0;byteBits = 0;
        if (passed > LAST_HALF && !recording) leader = 0;
        if (!level) halfCount = 1;
        return;
    }
    if (halfCount == 0) { if (!level) halfCount = 1;return; }
    if (passed > (HALF_ONE + HALF_ZERO) / 2) halves++;
    if (halfCount == 3) byteBits = byteBits << 1 | (halves < 2);                    // The first three say what it is. (The
    if (++halfCount <= HALVES) return;                                              // last of a byte can be longer.)
    halfCount = 1;halves = 0;
    if (++bitCount < BYTE_BITS) return;
    const bool good = (byteBits & 0x403) == 0x003;
    if (good || !recording) _Byte(good ? (byteBits >> 2) & 0xFF : -1);
    bitCount = 0;byteBits = 0;
}
