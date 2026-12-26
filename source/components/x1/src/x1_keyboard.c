// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      x1_keyboard.c
//      Purpose :   The keyboard, gamepads, and typing by itself
//      Date :      26th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      The 80C49 tells the computer the last key as its character, with a byte of what else is held (low for held) :
//
//          7   It is on the keypad, or is a function key       3   CAPS
//          6   There is a key                                  2   KANA
//          5   It is a repeat                                  1   SHIFT
//          4   GRAPH                                           0   CTRL
//
//      or, for games, a bit for each of 24 keys. A key of the PC's gives the character that is on it. The rest are by name :
//
//          Home HOME (CLR with Shift)      Insert INS      End BREAK       Left Alt GRAPH      Right Alt KANA, on and off
//          Page Up, Page Down ROLL UP, ROLL DOWN
//

#include <string.h>
#include "common_module.h"
#include "x1_module.h"
#include "keyboard_module.h"
#include "usb_keycodes.h"

#define KEYS            (0xE0)                                                      // USB codes that are looked at
#define REPEAT_FIRST    (400000)                                                    // Microseconds
#define REPEAT_NEXT     (60000)

enum { SHIFT_CTRL = 1,SHIFT_SHIFT = 2,SHIFT_KANA = 4,SHIFT_CAPS = 8,SHIFT_GRAPH = 16,SHIFT_REPEAT = 32,SHIFT_KEY = 64,SHIFT_PAD = 128 };

static uint8_t pads[2],held[2];                                                     // From gamepads, and control.py
static uint8_t joystick = 0;                                                        // Both, and the cursor keys
static bool isCaps = true,isKana = false;
static int cursors = 0;
static uint8_t shifts = 0xFF,code = 0;                                              // What the 80C49 says
static int now = -1,since = 0,repeats = 0;                                          // The key that is down : USB's, or a gamepad's from PAD
static bool isTold = true;

#define PAD             (0x100)                                                     // Then a character

//
//      With KANA, in the order of the characters 2C to 5F : then with SHIFT too.
//
static const uint8_t kana[2][0x34] = {
    { 0xC8,0xCE,0xD9,0xD2,0xDC,0xC7,0xCC,0xB1,0xB3,0xB4,0xB5,0xD4,0xD5,0xD6,0xB9,0xDA,0,0,0,0,0xDE,0xC1,0xBA,0xBF,0xBC,0xB2,
      0xCA,0xB7,0xB8,0xC6,0xCF,0xC9,0xD8,0xD3,0xD0,0xD7,0xBE,0xC0,0xBD,0xC4,0xB6,0xC5,0xCB,0xC3,0xBB,0xDD,0xC2,0xDF,0xB0,0xD1,0xCD,0xDB },
    { 0xA4,0xCE,0xA1,0xA5,0xA6,0xC7,0xCC,0xA7,0xA9,0xAA,0xAB,0xAC,0xAD,0xAE,0xB9,0xDA,0,0,0,0,0xDE,0xC1,0xBA,0xBF,0xBC,0xA8,
      0xCA,0xB7,0xB8,0xC6,0xCF,0xC9,0xD8,0xD3,0xD0,0xD7,0xBE,0xC0,0xBD,0xC4,0xB6,0xC5,0xCB,0xC3,0xBB,0xDD,0xAF,0xA2,0xB0,0xA3,0xCD,0xDB }
};

// *******************************************************************************************
//
//                                          Typing
//
// *******************************************************************************************

#define DOWN_FRAMES     (3)
#define KEY_FRAMES      (6)
#define LINE_FRAMES     (20)                                                        // After RETURN, for it to be done

static char typing[2048];
static int typeAt = -1,typeFrame = 0;                                               // -1 : not typing

void KEYType(const char *text) {
    strncpy(typing,text,sizeof(typing) - 1);
    typeAt = typeFrame = 0;
}
bool KEYIsTyping(void) { return typeAt >= 0; }

/**
 * @return     The character that is being typed, or 0
 */
static int _Typed(void) {
    if (typeAt < 0) return 0;
    const char c = typing[typeAt];
    if (c == '\0') { typeAt = -1;return 0; }
    const int code = (typeFrame < DOWN_FRAMES) ? (uint8_t)c : 0;
    if (++typeFrame >= ((c == '\n') ? LINE_FRAMES : KEY_FRAMES)) { typeFrame = 0;typeAt++; }
    return (code == '\n') ? '\r' : code;
}

// *******************************************************************************************
//
//                                 Gamepads, which are keys too
//
// *******************************************************************************************

void KEYSetCursors(int on) { cursors = on; }
int KEYGetCursors(void) { return cursors; }
void KEYSetJoystick(int n,uint8_t bits) { pads[n] = bits; }
void KEYHoldJoystick(int n,uint8_t bits) { held[n] = bits; }

/**
 * @brief      The keypad's digit for where a stick is, or 0.
 */
static int _Direction(uint8_t bits) {
    const int x = ((bits & JOY_RIGHT) ? 1 : 0) - ((bits & JOY_LEFT) ? 1 : 0),y = ((bits & JOY_UP) ? 1 : 0) - ((bits & JOY_DOWN) ? 1 : 0);
    return (x == 0 && y == 0) ? 0 : '5' + x + y * 3;
}

uint8_t KEYJoystick(int n) {
    const uint8_t b = (n == 0) ? joystick : pads[1] | held[1];
    return 0xFF ^ (((b & JOY_UP) ? 0x01 : 0) | ((b & JOY_DOWN) ? 0x02 : 0) | ((b & JOY_LEFT) ? 0x04 : 0) | ((b & JOY_RIGHT) ? 0x08 : 0) |
                   ((b & JOY_BUTTON) ? 0x20 : 0) | ((b & JOY_BUTTON2) ? 0x40 : 0));
}

uint8_t KEYGame(int n) {
    static const uint8_t letters[8] = { KEY_Q,KEY_W,KEY_E,KEY_A,KEY_D,KEY_Z,KEY_X,KEY_C };
    static const uint8_t keypad[8] = { KEY_KP7,KEY_KP4,KEY_KP1,KEY_KP8,KEY_KP2,KEY_KP9,KEY_KP6,KEY_KP3 };
    static const char digits[] = "74182963",characters[] = "\x1B" "1-+*\t \r";
    static const uint8_t others[8] = { KEY_ESC,KEY_1,KEY_KPMINUS,KEY_KPPLUS,KEY_KPASTERISK,KEY_TAB,KEY_SPACE,KEY_ENTER };
    const int typed = (typeAt >= 0) ? code : 0;
    uint8_t bits = 0;
    for (int i = 0;i < 8;i++) {
        const uint8_t key = (n == 0) ? letters[i] : (n == 1) ? keypad[i] : others[i];
        bool isDown = KBDIsUSBKeyDown(key);
        if (n == 0) isDown |= typed != 0 && (typed & 0xDF) == "QWEADZXC"[i];
        if (n == 1) isDown |= _Direction(joystick) == digits[i];
        if (n == 2) isDown |= typed != 0 && typed == characters[i];
        if (n == 2 && i == 6) isDown |= (joystick & JOY_BUTTON) != 0;
        if (isDown) bits |= 0x80 >> i;
    }
    if (n == 0 && (joystick & JOY_BUTTON2)) bits |= 0x04;                           // Z
    return bits;
}

// *******************************************************************************************
//
//                                      What is pressed
//
// *******************************************************************************************

static inline bool _Either(int left,int right) { return KBDIsUSBKeyDown(left) || KBDIsUSBKeyDown(right); }

/**
 * @brief      What a key gives, or 0.
 *
 * @param[in]  key    USB's code for it, or from PAD a character
 * @param      isPad  true if it is on the keypad, or is a function key
 */
static uint8_t _Code(int key,bool *isPad) {
    static const char unshifted[] = "1234567890\r\x1B\b\t -=[]\\#;'`,./";           // From KEY_1
    static const char withShift[] = "!\"#$%^&*()\r\x1B\x12\t _+{}|~:@|<>?";
    static const char keypad[] = "/*-+\r1234567890.";                               // From KEY_KPSLASH
    static const struct { uint8_t key,plain,shifted; } named[] = {
        { KEY_RIGHT,0x1C,0x1C },{ KEY_LEFT,0x1D,0x1D },{ KEY_UP,0x1E,0x1E },{ KEY_DOWN,0x1F,0x1F },{ KEY_HOME,0x0B,0x0C },{ KEY_INSERT,0x12,0x12 },
        { KEY_DELETE,0x08,0x12 },{ KEY_END,0x03,0x03 },{ KEY_PAGEUP,0x0E,0x0E },{ KEY_PAGEDOWN,0x0F,0x0F }
    };
    const bool isShift = _Either(KEY_LEFTSHIFT,KEY_RIGHTSHIFT),isControl = _Either(KEY_LEFTCTRL,KEY_RIGHTCTRL);
    *isPad = false;
    if (key >= PAD) { *isPad = key >= PAD + '1' && key <= PAD + '9';return key - PAD; }
    if (key >= KEY_F1 && key <= KEY_F5) { *isPad = true;return 0x71 + key - KEY_F1 + (isShift ? 5 : 0); }
    if (key >= KEY_KPSLASH && key < KEY_KPSLASH + (int)sizeof(keypad) - 1) { *isPad = true;return keypad[key - KEY_KPSLASH]; }
    for (unsigned i = 0;i < sizeof(named) / sizeof(named[0]);i++) if (key == named[i].key) return isShift ? named[i].shifted : named[i].plain;
    uint8_t c = 0;
    if (key >= KEY_A && key <= KEY_Z) c = 'A' + key - KEY_A;
    else if (key >= KEY_1 && key < KEY_1 + (int)sizeof(unshifted) - 1) c = ((isShift && !isKana) ? withShift : unshifted)[key - KEY_1];
    if (c == 0) return 0;
    if (isKana && c >= 0x2C && c <= 0x5F && kana[isShift][c - 0x2C] != 0) return kana[isShift][c - 0x2C];
    if (isControl && c >= 0x40) return c & 0x1F;
    if (c >= 'A' && c <= 'Z' && isShift == isCaps) c += 32;
    return (KBDIsUSBKeyDown(KEY_LEFTALT) && c > ' ') ? c | 0x80 : c;
}

/**
 * @brief      The key that is down : the one that is already, unless another is newer.
 */
static int _Down(void) {
    static bool was[KEYS];
    int new = -1;
    for (int k = KEY_A;k < KEYS;k++) {
        const bool isDown = KBDIsUSBKeyDown(k) && k != KEY_CAPSLOCK && !(cursors && k >= KEY_RIGHT && k <= KEY_UP);
        if (isDown && !was[k]) new = k;
        was[k] = isDown;
    }
    if (new >= 0) return new;
    if (now >= 0 && now < KEYS && was[now]) return now;
    for (int k = KEY_A;k < KEYS;k++) if (was[k]) return k;
    const int button = (pads[0] | held[0]) & (JOY_BUTTON | JOY_BUTTON2),direction = _Direction(joystick);
    static int lastButton = 0;
    const bool isNew = button != 0 && button != lastButton;                         // A button that is pressed is before a direction,
    lastButton = button;                                                            // but not while it is held.
    if (cursors && (isNew || (button != 0 && direction == 0))) return PAD + ((button & JOY_BUTTON) ? ' ' : 'Z');
    return (cursors && direction != 0) ? PAD + direction : -1;
}

/**
 * @brief      Once a frame : tell the computer if there is a new key, or none, or it repeats.
 */
void KEYUpdate(void) {
    static bool wasCaps = false,wasKana = false;
    if (KBDIsUSBKeyDown(KEY_CAPSLOCK) && !wasCaps) isCaps = !isCaps;
    if (KBDIsUSBKeyDown(KEY_RIGHTALT) && !wasKana) isKana = !isKana;
    wasCaps = KBDIsUSBKeyDown(KEY_CAPSLOCK);wasKana = KBDIsUSBKeyDown(KEY_RIGHTALT);
    joystick = pads[0] | held[0] | (KBDIsUSBKeyDown(KEY_LEFT) ? JOY_LEFT : 0) | (KBDIsUSBKeyDown(KEY_RIGHT) ? JOY_RIGHT : 0) |
               (KBDIsUSBKeyDown(KEY_UP) ? JOY_UP : 0) | (KBDIsUSBKeyDown(KEY_DOWN) ? JOY_DOWN : 0);
    if (cursors) joystick |= (KBDIsUSBKeyDown(KEY_SPACE) ? JOY_BUTTON : 0) | (KBDIsUSBKeyDown(KEY_Z) ? JOY_BUTTON2 : 0);
    bool isPad = false,isRepeat = false;
    const int typed = _Typed();
    const int key = (typeAt >= 0 || typed != 0) ? ((typed != 0) ? PAD + typed : -1) : _Down();
    since += mchFrameTime;
    if (key != now) { now = key;since = repeats = 0; }
    else if (key >= 0 && typeAt < 0 && since >= ((repeats == 0) ? REPEAT_FIRST : REPEAT_NEXT)) { since = 0;repeats++;isRepeat = true; }
    const uint8_t c = (key < 0) ? 0 : _Code(key,&isPad);
    if (typeAt >= 0) isPad = false;
    const uint8_t s = 0xFF ^ ((c != 0 ? SHIFT_KEY : 0) | (isPad ? SHIFT_PAD : 0) | ((repeats > 0) ? SHIFT_REPEAT : 0) | (isCaps ? SHIFT_CAPS : 0) | (isKana ? SHIFT_KANA : 0) |
                              (KBDIsUSBKeyDown(KEY_LEFTALT) ? SHIFT_GRAPH : 0) | (_Either(KEY_LEFTSHIFT,KEY_RIGHTSHIFT) ? SHIFT_SHIFT : 0) |
                              (_Either(KEY_LEFTCTRL,KEY_RIGHTCTRL) ? SHIFT_CTRL : 0));
    if (s != shifts || c != code || isRepeat) isTold = false;
    shifts = s;code = c;
    if (!isTold) isTold = SUBKeyboard();
}

uint8_t KEYShifts(void) { return shifts; }
uint8_t KEYCode(void) { return code; }
void KEYReset(void) { isTold = true;typeAt = -1;isCaps = true;isKana = false; }
bool KEYGetKana(void) { return isKana; }
void KEYSetKana(bool on) { isKana = on; }
