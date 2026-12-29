// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      input.c
//      Purpose :   Keys for the emulator itself, gamepads, and typing by itself
//      Date :      26th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Ctrl-Esc        Turn it off and on
//

#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "x1.h"
#include "x1_module.h"
#include "usb_keycodes.h"
#include "roms_module.h"
#include "input.h"
#include "menu.h"
#ifdef CPU_DEBUGGER
#include "z80_debugger.h"
#endif

#define CTRL            (0x11)                                                      // Either
#define DEAD            (64)                                                        // A stick this near its middle is there

static volatile bool resetWanted = false,turboWanted = false;
static char *toType = NULL;
#define READY_FRAMES    (90)                                                        // It has wanted keys for so long, and done nothing with a disk.

static void _KeyChanged(uint8_t code,uint8_t modifiers,bool isDown) {               // (This is in the keyboard's task.)
    if (!isDown || MENKey(code)) return;
    #ifdef CPU_DEBUGGER
    DBGKeyPressed(code);
    #endif
    if (code == KEY_ESC && (modifiers & CTRL)) resetWanted = true;
    if (code == KEY_F12 && (modifiers & CTRL)) turboWanted = true;
}

void INPInitialise(void) { KBDSetKeyHandler(_KeyChanged); }

void INPTypeWhenReady(const char *text) {
    free(toType);
    toType = strdup(text);
    char *to = toType;
    for (const char *p = text;*p != '\0' && toType != NULL;p++) if (p[0] == '\\' && p[1] == 'n') { *to++ = '\n';p++; } else *to++ = *p;
    if (toType != NULL) *to = '\0';
}

void INPRestart(void) { KEYType("");free(toType);toType = NULL;MCHReset(); }

bool INPIsTape(const char *name) {
    const char *type = strrchr(name,'.');
    return type != NULL && (strcasecmp(type,".tap") == 0 || strcasecmp(type,".wav") == 0);
}

/**
 * @brief      Put in a disk, or a tape without one, as a disk is looked at first. Then restart.
 */
bool INPStart(const char *name) {
    const bool isTape = INPIsTape(name);
    if (isTape ? !TAPInsert(name) : !DSKInsert(0,name)) return false;
    if (isTape) DSKInsert(0,"");
    INPRestart();
    return true;
}

void INPFrame(void) {
    static int ready = 0;
    ready = (SUBWantsKeys() && !DSKIsBusy() && !TAPIsTurning()) ? ready + 1 : 0;
    if (ready < READY_FRAMES || toType == NULL) return;
    KEYType(toType);
    free(toType);toType = NULL;
}

void INPUpdate(void) {
    for (int i = 0;i < 2;i++) {
        const HIDGAMEPAD *p = HIDReadGamepad(i);
        uint8_t bits = 0;
        if (p != NULL && p->connected) {
            const int x = (p->dx != 0) ? p->dx * 128 : p->lx,y = (p->dy != 0) ? p->dy * 128 : p->ly;
            bits = ((x < -DEAD) ? JOY_LEFT : 0) | ((x > DEAD) ? JOY_RIGHT : 0) | ((y < -DEAD) ? JOY_UP : 0) | ((y > DEAD) ? JOY_DOWN : 0) |
                   ((p->a || p->x) ? JOY_BUTTON : 0) | ((p->b || p->y) ? JOY_BUTTON2 : 0);
        }
        KEYSetJoystick(i,bits);
    }
    if (turboWanted) { turboWanted = false;MCHSetTurbo(!MCHGetTurbo()); }
    if (resetWanted) { resetWanted = false;INPRestart(); }
}
