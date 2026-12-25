// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      aquarius_keyboard.c
//      Purpose :   The Aquarius+'s keyboard : the key matrix, and the keyboard buffer.
//      Date :      23rd December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#include <string.h>
#include "aquarius_module_local.h"
#include "keyboard_module.h"
#include "usb_keycodes.h"
#ifdef CPU_DEBUGGER
#include "z80_debugger.h"
#endif

#define BUFFER_SIZE     (16)                                                        // It holds one less.
#define REPEAT_DELAY    (480)                                                       // ms before a held key repeats,
#define REPEAT_RATE     (48)                                                        // then ms between repeats.
#define TYPE_SIZE       (4096)                                                      // The most AQType() can have waiting
#define TYPE_POLLS      (6)                                                         // Looks for a key, finding none, before each,
#define TYPE_GAP        (600)                                                       // no more than this many T-states apart,
#define TYPE_SLOWLY     (200)                                                       // or this many, however far apart (INKEY$)
#define MOD_SHIFT       (KEY_MOD_LSHIFT|KEY_MOD_RSHIFT)
#define MOD_CTRL        (KEY_MOD_LCTRL|KEY_MOD_RCTRL)

static uint8_t matrix[8] = { 0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF };             // Each row, 0 bits are keys down.
static uint8_t buffer[BUFFER_SIZE];                                                 // The characters typed
static int readIndex = 0,writeIndex = 0;
static int mode = 0;                                                                // AQKEY_ values
static bool capsLock = false;
static uint8_t repeatKey = 0,repeatCharacter = 0;                                   // What repeats, and when it next does
static uint32_t repeatTime = 0;

static uint8_t typing[TYPE_SIZE];                                                   // Typed by AQType(), and not taken yet
static int typeStart = 0,typeLength = 0;
static int polls = 0;                                                               // Looks for a key since the last one

//
//      The matrix : the USB code of each key, by row.
//
static const uint8_t matrixKeys[64] = {
    KEY_EQUAL,KEY_BACKSPACE,KEY_APOSTROPHE,KEY_ENTER,KEY_SEMICOLON,KEY_DOT,KEY_INSERT,KEY_DELETE,
    KEY_MINUS,KEY_SLASH,KEY_0,KEY_P,KEY_L,KEY_COMMA,KEY_UP,KEY_RIGHT,
    KEY_9,KEY_O,KEY_K,KEY_M,KEY_N,KEY_J,KEY_LEFT,KEY_DOWN,
    KEY_8,KEY_I,KEY_7,KEY_U,KEY_H,KEY_B,KEY_HOME,KEY_END,
    KEY_6,KEY_Y,KEY_G,KEY_V,KEY_C,KEY_F,KEY_PAGEUP,KEY_PAGEDOWN,
    KEY_5,KEY_T,KEY_4,KEY_R,KEY_D,KEY_X,KEY_PAUSE,KEY_SYSRQ,
    KEY_3,KEY_E,KEY_S,KEY_Z,KEY_SPACE,KEY_A,KEY_COMPOSE,KEY_TAB,
    KEY_2,KEY_W,KEY_1,KEY_Q,KEY_LEFTSHIFT,KEY_LEFTCTRL,KEY_LEFTALT,KEY_LEFTMETA
};

//
//      The buffer : what the keys from A ($04) to / ($38) give, without and with SHIFT, and
//      those from F1 ($3A) to the keypad's . ($63). Escape is 3, as CTRL-C is.
//
static const char unshifted[] = "abcdefghijklmnopqrstuvwxyz1234567890\r\x03\x08\t -=[]\\\\;'`,./";
static const char shifted[]   = "ABCDEFGHIJKLMNOPQRSTUVWXYZ!@#$%^&*()\r\x03\x08\t _+{}||:\"~<>?";
static const uint8_t others[] = {
    0x80,0x81,0x82,0x83,0x84,0x85,0x86,0x87,0x90,0x91,0x92,0x93,                    // F1-F12
    0x88,0,0x89,0x9D,0x9B,0x8A,0x7F,0x9A,0x8B,                                      // Print Screen, Scroll Lock, Pause,
    0x8E,0x9E,0x9F,0x8F,0,                                                          // Insert, Home, Page Up, Delete, End, Page
    '/','*','-','+','\r','1','2','3','4','5','6','7','8','9','0','.'                // Down ; right, left, down, up, Num Lock
};

// *******************************************************************************************
//
//                                      What the Z80 sees
//
// *******************************************************************************************

/**
 * @brief      A reset empties the buffer. (The matrix is the keys that are down, whatever.)
 */
void AQKeyboardReset(void) {
    readIndex = writeIndex = 0;repeatKey = 0;
}

/**
 * @brief      Read the matrix.
 *
 * @param[in]  rows  The high half of the address : each 0 bit reads a row.
 *
 * @return     The rows together, 0 bits for keys down.
 */
uint8_t AQKeyboardRead(uint8_t rows) {
    uint8_t data = 0xFF;
    for (int i = 0;i < 8;i++) if (!(rows & (1 << i))) data &= matrix[i];
    return data;
}

/**
 * @brief      Take the next character typed.
 *
 * @return     The character, or 0 if there is none.
 */
uint8_t AQKeyBufferRead(void) {
    uint8_t c = AQKeyBufferPeek();
    if (c == 0 && typeStart < typeLength) {                                         // Type the next, if a key is waited for.
        static uint64_t lastPoll = 0;                                               // (BASIC also looks, for CTRL-C, between
        static int slowPolls = 0;                                                   // statements, and would lose it.)
        uint64_t now = AQGetStatistics()->cycles;
        if (now - lastPoll > TYPE_GAP) polls = 0;
        lastPoll = now;
        if (++polls >= TYPE_POLLS || ++slowPolls >= TYPE_SLOWLY) { c = typing[typeStart++];slowPolls = 0; }
    }
    if (c != 0) polls = 0;
    if (readIndex != writeIndex) readIndex = (readIndex + 1) % BUFFER_SIZE;
    return c;
}

uint8_t AQKeyBufferPeek(void) { return (readIndex == writeIndex) ? 0 : buffer[readIndex]; }
void AQKeyBufferClear(void) { readIndex = writeIndex = polls = 0; }

void AQKeyboardSetMode(int newMode) { mode = newMode; }
int AQKeyboardGetMode(void) { return mode; }

/**
 * @brief      Type some text : each character is given to the Z80 when it wants one. It goes in
 *             the keyboard buffer, not the matrix.
 *
 * @param[in]  text    The characters, as the buffer has them
 * @param[in]  length  How many
 *
 * @return     false if there is no room.
 */
bool AQType(const uint8_t *text,int length) {
    if (typeStart == typeLength) typeStart = typeLength = 0;
    if (typeLength + length > TYPE_SIZE) return false;
    memcpy(typing + typeLength,text,length);typeLength += length;
    return true;
}

/**
 * @return     How many characters are still to be typed.
 */
int AQTypingLeft(void) { return typeLength - typeStart; }
void AQStopTyping(void) { typeStart = typeLength = 0; }

// *******************************************************************************************
//
//                                          The keys
//
// *******************************************************************************************

/**
 * @brief      Put a character in the buffer.
 *
 * @return     false if it is full, and it is lost.
 */
bool AQKeyBufferAdd(uint8_t c) {
    int next = (writeIndex + 1) % BUFFER_SIZE;
    if (next == readIndex) return false;
    buffer[writeIndex] = c;writeIndex = next;
    return true;
}

/**
 * @brief      The character a key gives.
 *
 * @param[in]  code       Its USB code
 * @param[in]  modifiers  Which are down
 *
 * @return     The character, 0 for none
 */
static uint8_t _Character(uint8_t code,uint8_t modifiers) {
    uint8_t c = 0;
    bool shift = (modifiers & MOD_SHIFT) != 0;
    if (code == KEY_102ND) code = KEY_BACKSLASH;
    if (code >= KEY_A && code <= KEY_SLASH) c = shift ? shifted[code - KEY_A] : unshifted[code - KEY_A];
    if (code >= KEY_F1 && code < KEY_F1 + (int)sizeof(others)) c = others[code - KEY_F1];
    if (modifiers & MOD_CTRL) {                                                     // CTRL-A is 1, and CTRL-@ is 128, as 0
        if (c == '\t') c = 0;                                                       // can't be. (CTRL-Tab is the ESP32's.)
        else if (c == '@') c = 0x80;
        else if (c >= 'a' && c <= 'z') c = c - 'a' + 1;
        else if (c >= 'A' && c <= '_') c = c - 'A' + 1;
    } else if (shift && c == '\t') c = 0x8C;
    if (capsLock && ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'))) c ^= 0x20;
    return c;
}

static bool (*keyFilter)(uint8_t usbCode) = NULL;                                   // The menu's
void AQSetKeyFilter(bool (*filter)(uint8_t usbCode)) { keyFilter = filter; }

/**
 * @brief      A key has gone down or up.
 */
static void _KeyHandler(uint8_t code,uint8_t modifiers,bool isDown) {
    #ifdef CPU_DEBUGGER
    if (isDown && DBGIsStopped()) return;                                           // It is the debugger's.
    #endif
    if (isDown && code == KEY_ESC && (modifiers & MOD_CTRL)) { AQRestart(false);return; } // The reset key

    if (isDown && keyFilter != NULL && keyFilter(code)) return;                     // It is the menu's.
    if (AQControllerKey(code,isDown)) return;                                       // It is the hand controller's.
    uint8_t key = code;                                                             // Either SHIFT, CTRL, ALT or GUI
    bool down = isDown;
    if (code >= KEY_LEFTCTRL && code <= KEY_RIGHTMETA) {
        key = KEY_LEFTCTRL + (code & 3);
        down = (modifiers & (0x11 << (code & 3))) != 0;
    }
    for (int i = 0;i < 64;i++) {
        if (matrixKeys[i] == key) {
            if (down) matrix[i >> 3] &= ~(1 << (i & 7)); else matrix[i >> 3] |= 1 << (i & 7);
        }
    }

    if (code == KEY_ESC) {                                                          // Escape is CTRL-C here too.
        bool ctrl = isDown || (modifiers & MOD_CTRL);
        if (isDown) matrix[4] &= ~0x10; else matrix[4] |= 0x10;
        if (ctrl) matrix[7] &= ~0x20; else matrix[7] |= 0x20;
    }

    repeatKey = 0;                                                                  // Any change stops the repeat.
    if (!isDown) return;
    if (code == KEY_CAPSLOCK) capsLock = !capsLock;
    uint8_t c = _Character(code,modifiers);
    if (c == 0) return;
    AQKeyBufferAdd(c);
    repeatKey = code;repeatCharacter = c;repeatTime = COMClock() + REPEAT_DELAY;
}

/**
 * @brief      Repeat a key that is held. Call it all the time.
 */
void AQKeyboardUpdate(void) {
    if (repeatKey == 0 || (int32_t)(COMClock() - repeatTime) < 0) return;
    if (mode & AQKEY_REPEAT) AQKeyBufferAdd(repeatCharacter);
    repeatTime += REPEAT_RATE;
}

/**
 * @brief      Start getting keys.
 */
void AQKeyboardInitialise(void) {
    KBDInitialise();
    KBDSetKeyHandler(_KeyHandler);
}
