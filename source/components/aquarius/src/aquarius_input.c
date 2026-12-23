// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      aquarius_input.c
//      Purpose :   The hand controllers, gamepads and mouse.
//      Date :      23rd December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      The hand controllers are read through the first AY's ports. A gamepad works one : its
//      stick or D-pad is the disc, and A, B, X, Y and the shoulders are K1 to K6. The keyboard
//      can work the first too, if that is chosen.
//
//      Programs can also ask the ESP32 for the gamepads themselves, and the mouse.
//

#include <string.h>
#include "aquarius_module_local.h"
#include "hid_module.h"
#include "usb_keycodes.h"

#define PLAYERS         (2)
#define DEAD_ZONE       (51)                                                        // How far a stick must be, of 128
#define PICTURE_LEFT    (160)                                                       // On the display, where the Aquarius+'s 0,0
#define PICTURE_TOP     (48)                                                        // is, and how big its pixels are.
#define PICTURE_SCALE   (3)

//
//      The disc has 16 directions. These are the bits for each, clockwise from right.
//
static const uint8_t disc[16] = {
    0x02,0x12,0x13,0x03,0x01,0x11,0x19,0x09,0x08,0x18,0x1C,0x0C,0x04,0x14,0x16,0x06
};
static const uint8_t keys[6] = { 0x40,0x84,0xA0,0x20,0x82,0x81 };                   // K1 to K6
static const uint16_t padButtons[6] = { HIDPAD_A,HIDPAD_B,HIDPAD_X,HIDPAD_Y,HIDPAD_LB,HIDPAD_RB };

static bool useKeyboard = false;                                                    // The keyboard is a hand controller.
static uint8_t keyboardHeld[10];                                                    // Right, down, left, up, K1-K6 : keys down
static const uint8_t keyboardKeys[10] = {
    KEY_RIGHT,KEY_DOWN,KEY_LEFT,KEY_UP,KEY_INSERT,KEY_HOME,KEY_PAGEUP,KEY_DELETE,KEY_END,KEY_PAGEDOWN
};

static int mouseDivisor = AQ_MOUSE_DIVISOR;
static float mouseX = 0,mouseY = 0;
static int mouseWheel = 0;

// *******************************************************************************************
//
//                                    The hand controllers
//
// *******************************************************************************************

/**
 * @brief      The disc's bits for a direction.
 *
 * @param[in]  dx    -1, 0 or 1 (right)
 * @param[in]  dy    -1, 0 or 1 (down)
 */
static uint8_t _Direction(int dx,int dy) {
    static const int8_t directions[3][3] = { { 10,12,14 },{ 8,-1,0 },{ 6,4,2 } };   // [dy+1][dx+1]
    int n = directions[dy+1][dx+1];
    return n < 0 ? 0 : disc[n];
}

/**
 * @brief      The disc's bits for a stick. Each direction has 22.5 degrees : it is the one
 *             that the stick is furthest along.
 */
static uint8_t _Stick(int x,int y) {
    static const int8_t cosine[16] = { 64,59,45,24,0,-24,-45,-59,-64,-59,-45,-24,0,24,45,59 };
    if (x * x + y * y < DEAD_ZONE * DEAD_ZONE) return 0;
    int best = 0,most = -1;
    for (int i = 0;i < 16;i++) {
        int along = x * cosine[i] + y * cosine[(i + 12) & 15];                      // (The sine)
        if (along > most) { most = along;best = i; }
    }
    return disc[best];
}

/**
 * @brief      A key has gone down or up : is it the hand controller's ?
 *
 * @return     true if so, and nothing else should see it.
 */
bool AQControllerKey(uint8_t code,bool isDown) {
    for (int i = 0;i < 10;i++) {
        if (keyboardKeys[i] == code) {
            if (!useKeyboard && isDown) return false;
            bool was = keyboardHeld[i];
            keyboardHeld[i] = isDown;
            return useKeyboard || was;                                              // (Let go after it was turned off)
        }
    }
    return false;
}

void AQSetKeyboardController(bool on) { useKeyboard = on; }
bool AQGetKeyboardController(void) { return useKeyboard; }

/**
 * @brief      Work out what the hand controllers are now.
 */
static void _Controllers(void) {
    for (int n = 0;n < PLAYERS;n++) {
        uint8_t pressed = 0;
        const HIDGAMEPAD *pad = HIDReadGamepad(n);
        if (pad != NULL && pad->connected) {
            pressed = _Stick(pad->lx,pad->ly);
            if (pressed == 0) pressed = _Direction(pad->dx,pad->dy);
            for (int i = 0;i < 6;i++) if (pad->buttons & padButtons[i]) pressed |= keys[i];
        }
        if (n == 0) {
            const uint8_t *k = keyboardHeld;
            pressed |= _Direction((k[0] != 0) - (k[2] != 0),(k[1] != 0) - (k[3] != 0));
            for (int i = 0;i < 6;i++) if (k[4+i]) pressed |= keys[i];
        }
        AQSetController(n,~pressed);
    }
}

/**
 * @brief      A gamepad, for GETGAMECTRL.
 *
 * @param[in]  n     0 or 1
 * @param      data  Left X and Y, right X and Y, the triggers, and the buttons, low then high.
 *                   All 0 if there isn't one.
 *
 * @return     false if there can't be.
 */
bool AQGetGamepad(int n,uint8_t data[8]) {
    memset(data,0,8);
    if (n >= PLAYERS) return false;
    const HIDGAMEPAD *pad = HIDReadGamepad(n);
    if (pad == NULL || !pad->connected) return true;
    data[0] = pad->lx;data[1] = pad->ly;data[2] = pad->rx;data[3] = pad->ry;
    data[4] = pad->lt;data[5] = pad->rt;data[6] = pad->buttons;data[7] = pad->buttons >> 8;
    return true;
}

// *******************************************************************************************
//
//                                          The mouse
//
// *******************************************************************************************

/**
 * @brief      Move the mouse. On the PC it follows the pointer, if there is a window.
 */
static void _Mouse(void) {
    static int32_t lastX = 0,lastY = 0,lastWheel = 0;
    int32_t x,y,wheel = HIDGetMouseWheel();
    int px,py;
    if (!HIDGetMouseMovement(&x,&y)) return;
    mouseX += (float)(x - lastX) / mouseDivisor;mouseY += (float)(y - lastY) / mouseDivisor;
    lastX = x;lastY = y;
    if (HIDGetPointer(&px,&py)) {
        mouseX = (float)(px - PICTURE_LEFT) / PICTURE_SCALE;
        mouseY = (float)(py - PICTURE_TOP) / PICTURE_SCALE;
    }
    mouseX = (mouseX < 0) ? 0 : (mouseX > 319) ? 319 : mouseX;
    mouseY = (mouseY < 0) ? 0 : (mouseY > 199) ? 199 : mouseY;
    mouseWheel += wheel - lastWheel;lastWheel = wheel;
}

/**
 * @brief      The mouse, for GETMOUSE.
 *
 * @param      data  X, low then high ; Y ; the buttons (left, right, middle) ; and how far the
 *                   wheel has moved since the last time.
 *
 * @return     false if there isn't one.
 */
bool AQGetMouse(uint8_t data[5]) {
    int32_t x,y,buttons;
    if (!HIDGetMouseMovement(&x,&y)) return false;
    _Mouse();
    HIDGetMouseStatus(NULL,NULL,&buttons);
    data[0] = (int)mouseX & 0xFF;data[1] = (int)mouseX >> 8;data[2] = (int)mouseY;
    data[3] = (buttons & 1) | ((buttons & 4) >> 1) | ((buttons & 2) << 1);
    data[4] = (mouseWheel < -128) ? -128 : (mouseWheel > 127) ? 127 : mouseWheel;
    mouseWheel = 0;
    return true;
}

/**
 * @brief      How slow the mouse is : its movement is divided by this.
 */
void AQSetMouseDivisor(int divisor) { if (divisor > 0) mouseDivisor = divisor; }
int AQGetMouseDivisor(void) { return mouseDivisor; }

/**
 * @brief      Read the pads and mouse. Call it all the time.
 */
void AQInputUpdate(void) {
    _Controllers();
    _Mouse();
}
