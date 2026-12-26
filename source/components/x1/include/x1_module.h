// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      x1_module.h
//      Purpose :   The Sharp X1 and X1 turbo : a Z80, a 6845, characters and three planes, and an AY-3-8910
//      Date :      26th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once

#include <stdint.h>
#include <stdbool.h>
#include "z80_module.h"
#include "wd1793_module.h"
#include "roms_module.h"

#define MCH_CLOCK       (4000000)
#define MCH_LINES       (480)                                                       // The most that are shown
#define MCH_COLUMNS     (80)
#define MCH_MAX_SPEED   (16)
#define MCH_DRIVES      (4)

typedef enum { X1_PLAIN,X1_TURBO,MCH_MODELS } MCHMODEL;
typedef enum { ROM_IPL,ROM_IPL_TURBO,ROM_FONT8,ROM_FONT16,ROM_KANJI1,ROM_KANJI2,ROM_KANJI3,ROM_KANJI4,MCH_ROMS } MCHROM;

//
//      A line to be drawn.
//
typedef struct {
    uint16_t line,height;                                                           // and how many there are
    uint8_t columns;                                                                // 40, 80 or any. 0 : nothing is shown
    bool isWide;                                                                    // Each pixel is two
    bool isHigh;                                                                    // 400 lines
    uint8_t priority,palette[3];                                                    // Which colours are in front ; blue, red, green for each
    uint8_t text[3][MCH_COLUMNS];                                                   // Blue, red, green
    uint8_t graphics[3][MCH_COLUMNS];
    bool isAll;                                                                     // Draw it even if it is the same. (This has to be the last.)
} MCHLINE;

typedef struct {
    uint64_t cycles,busy;                                                           // T-states, and microseconds
    uint32_t frames,drawn;
    int outOfStep;                                                                  // With the display, microseconds. -1 : not kept
} MCHSTATISTICS;

//      x1_machine.c
extern int mchFrameTime;                                                            // Microseconds, which the 6845 is told
bool MCHInitialise(void);                                                           // false if there isn't enough memory
void MCHSetROMs(ROMFILE *roms);                                                     // In MCHROM's order, before MCHReset()
const char *MCHMissingROMs(void);                                                   // What it can't start without, or ""
const char *MCHModelName(int model);
bool MCHHasModel(int model);                                                        // Its ROMs are there
void MCHSetModel(int model);                                                        // From the next reset
int MCHGetModel(void);
void MCHSetFM(int on);                                                              // The FM board is in
int MCHGetFM(void);
void MCHSetMonitor(int isHigh);                                                     // One that has 400 lines, from the next reset
int MCHGetMonitor(void);
void MCHReset(void);                                                                // Turn it off, and on
void MCHPressReset(void);                                                           // The button at the back : IPL
void MCHPressNMI(void);                                                             // and the other, at the front
void MCHSetTurbo(bool on);                                                          // The Z80 has all the time there is
bool MCHGetTurbo(void);
void MCHAdjustTurbo(int taken,int most);                                            // After a frame, microseconds
void MCHRunFrame(bool draw);
int64_t MCHClock(void);                                                             // T-states since the start
int64_t MCHNow(void);                                                               // and in the middle of an instruction
int MCHLineNow(void);
uint8_t MCHPeek(uint16_t address);                                                  // As the Z80 sees it, but nothing happens
void MCHPoke(uint16_t address,uint8_t data);
uint8_t MCHVideo(uint16_t port);                                                    // The video memory
void MCHKeyInterrupt(int vector);                                                   // From the keyboard's processor. -1 : none
FDC *MCHDisks(void);
//      x1_run.c
bool MCHUpdate(void);                                                               // Run a frame, if it is time for one
void MCHSetSpeed(int times);                                                        // 0 is flat out
int MCHGetSpeed(void);
void MCHPause(bool on);
bool MCHIsPaused(void);
void MCHRunFrames(uint32_t frames);                                                 // Then pause
uint32_t MCHFramesLeft(void);
void MCHDrawNextFrame(void);
MCHSTATISTICS *MCHGetStatistics(void);
//      x1_video.c
bool VIDInitialise(void);
void VIDFrame(void);                                                                // That is all of a frame. (Its last line may not have been sent)
bool VIDReady(void);                                                                // The last frame has all been drawn
void VIDFlush(void);                                                                // Wait until it has
bool VIDTakeRedraw(void);                                                           // VIDRedraw() was called : told once
void VIDRedraw(void);                                                               // All of the next
void VIDLine(const MCHLINE *l);
//      x1_sound.c
bool AUDInitialise(int sampleRate);
void AUDReset(void);
void AUDFill(int16_t *stereo,int frames);
void AUDAdvance(int64_t now);                                                       // The machine has got to here
void AUDSelectAY(int reg);
int AUDSelectedAY(void);
uint8_t AUDReadAY(void);
void AUDWriteAY(uint8_t data,int64_t now);
uint8_t AUDReadFM(int64_t now);                                                     // The YM2151's status
void AUDWriteFM(int reg,uint8_t data,int64_t now);                                  // 0 : which register, 1 : its data
//      x1_sub.c : the 80C49 that has the keyboard, the tape's buttons and the clock
void SUBReset(void);
uint8_t SUBRead(void);
void SUBWrite(uint8_t data);
bool SUBHasData(void);
bool SUBKeyboard(void);                                                             // A key has changed. false : tell it again
bool SUBWantsKeys(void);                                                            // It interrupts
//      x1_tape.c
bool TAPInsert(const char *name);                                                   // On the storage, or "" for none
bool TAPInsertData(const char *name,const uint8_t *data,int size);                  // Or one that has been read
const char *TAPWhere(void);
int TAPPosition(void);                                                              // Percent
void TAPRewind(void);
void TAPSetFast(int on);                                                            // Run flat out while it turns
int TAPGetFast(void);
bool TAPIsTurning(void);
bool TAPIsIn(void);
bool TAPAtEnd(void);
void TAPCommand(int command,int64_t now);                                           // A button, from the 80C49
int TAPStatus(void);                                                                // The last that is still so
bool TAPTakeBreak(void);                                                            // It has stopped : told once
uint8_t TAPRead(int64_t now);                                                       // 0 or 1
void TAPWrite(int bit,int64_t now);
void TAPReset(void);
void TAPUpdate(void);                                                               // Each frame : saves it, when it is quiet
void TAPSave(void);
//      x1_disk.c : .d88 and .2d
bool DSKInsert(int drive,const char *name);                                         // On the storage, or "" for none
bool DSKInsertData(int drive,const char *name,const uint8_t *data,int size);
const char *DSKWhere(int drive);
bool DSKIsBusy(void);
void DSKUpdate(void);                                                               // Each frame : save what has changed
void DSKSave(void);
//      x1_keyboard.c
enum { JOY_LEFT = 1,JOY_RIGHT = 2,JOY_UP = 4,JOY_DOWN = 8,JOY_BUTTON = 16,JOY_BUTTON2 = 32 };
void KEYUpdate(void);                                                               // Once a frame
void KEYType(const char *text);
bool KEYIsTyping(void);
void KEYSetJoystick(int n,uint8_t bits);                                            // From a gamepad : JOY_xxx
void KEYHoldJoystick(int n,uint8_t bits);                                           // From control.py
void KEYSetCursors(int on);                                                         // The cursor keys, space and Z are the joystick and keypad too
int KEYGetCursors(void);
uint8_t KEYJoystick(int n);                                                         // As the AY's port has it, 0 for pressed
uint8_t KEYShifts(void);                                                            // The 80C49's two bytes,
uint8_t KEYCode(void);
uint8_t KEYGame(int n);                                                             // and its three for games
void KEYReset(void);
bool KEYGetKana(void);                                                              // KANA is locked
void KEYSetKana(bool on);
