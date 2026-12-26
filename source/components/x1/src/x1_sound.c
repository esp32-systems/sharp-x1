// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      x1_sound.c
//      Purpose :   The AY-3-8910, and the FM board's YM2151, together
//      Date :      26th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      The AY's samples are made by the machine as it runs (ay8910.c). The YM2151 takes much longer, so it is done when they are
//      played, on core 1. What is written to it is queued, with how many of the AY's samples had been made then.
//
//      Its own samples are 62500 a second, so each of the output's is between two of them.
//

#include <string.h>
#include "common_module.h"
#include "sound_module.h"
#include "ay8910_module.h"
#include "ym2151_module.h"
#include "x1_module.h"

#define EVENTS          (4096)                                                      // A power of 2
#define BLOCK           (128)                                                       // The most made at once
#define YM_RATE         (YM_CLOCK / YM_CLOCKS_A_SAMPLE)
#define QUIET           (0x20)                                                      // The registers from here are the sound's

typedef struct { uint32_t at;uint8_t reg,data; } EVENT;

static EVENT events[EVENTS];
static uint32_t eventIn = 0,eventOut = 0;                                           // Counts, not places
static bool isLost = false,isUsed = false,isResetWanted = false;                    // The queue was full ; it has ever been written to
static uint8_t registers[256];
static int selected = 0;
static int64_t busyUntil = 0;
static uint32_t played = 0;                                                         // The AY's samples that were
static uint32_t step = 0,place = 0;                                                 // 16.16, in the YM2151's samples
static int16_t left[BLOCK * 3],right[BLOCK * 3];
static int16_t last[2] = { 0,0 };                                                   // The sample before those

#define GET(v)      __atomic_load_n(&(v),__ATOMIC_ACQUIRE)
#define SET(v,n)    __atomic_store_n(&(v),n,__ATOMIC_RELEASE)

bool AUDInitialise(int sampleRate) {
    AYInitialise(sampleRate,MCH_CLOCK / 2);
    YMInitialise();YMReset();
    step = ((uint64_t)YM_RATE << 16) / sampleRate;
    return true;
}

void AUDReset(void) {
    AYReset();YMTimerReset();
    selected = 0;busyUntil = 0;
    memset(registers,0,sizeof(registers));
    SET(isResetWanted,true);
}

// *******************************************************************************************
//
//                                    What the Z80 sees of the YM2151
//
// *******************************************************************************************

uint8_t AUDReadFM(int64_t now) { return ((now < busyUntil) ? 0x80 : 0) | YMTimerStatus(now / YM_CLOCKS_A_SAMPLE); }

void AUDWriteFM(int reg,uint8_t data,int64_t now) {
    if (reg == 0) { selected = data;return; }
    busyUntil = now + YM_BUSY_CLOCKS;                                               // (Its clock is the Z80's.)
    if (selected >= 0x10 && selected <= 0x14) { YMTimerWrite(selected,data,now / YM_CLOCKS_A_SAMPLE);return; }
    registers[selected] = data;
    SET(isUsed,true);
    if (eventIn - GET(eventOut) >= EVENTS) { SET(isLost,true);return; }
    events[eventIn % EVENTS] = (EVENT){ AYMade(),selected,data };
    SET(eventIn,eventIn + 1);
}

// *******************************************************************************************
//
//                                         What is played
//
// *******************************************************************************************

static void _Recover(void) {                                                        // Some was lost : all of it as it is now
    SET(isLost,false);
    SET(eventOut,GET(eventIn));
    for (int i = 0;i < 8;i++) YMWrite(8,i);
    for (int r = QUIET;r < 256;r++) YMWrite(r,registers[r]);
}

/**
 * @brief      Add the YM2151's to some of the output.
 */
static void KEEPINRAM(_AddFM)(int16_t *stereo,int frames) {
    while (frames > 0) {
        const int n = (frames > BLOCK) ? BLOCK : frames;
        const int wanted = (place + n * step) >> 16;
        if (wanted > 0) YMMake(left,right,wanted);
        for (int i = 0;i < n;i++,stereo += 2) {
            place += step;
            const int at = (int)(place >> 16) - 1,f = (place & 0xFFFF) >> 1;        // Between at and the one before it
            const int l1 = (at < 0) ? last[0] : left[at],r1 = (at < 0) ? last[1] : right[at];
            const int l0 = (at < 1) ? last[0] : left[at - 1],r0 = (at < 1) ? last[1] : right[at - 1];
            const int l = stereo[0] + l0 + (((l1 - l0) * f) >> 15),r = stereo[1] + r0 + (((r1 - r0) * f) >> 15);
            stereo[0] = (l > 32767) ? 32767 : (l < -32768) ? -32768 : l;
            stereo[1] = (r > 32767) ? 32767 : (r < -32768) ? -32768 : r;
        }
        if (wanted > 0) { last[0] = left[wanted - 1];last[1] = right[wanted - 1]; }
        place -= (uint32_t)wanted << 16;
        frames -= n;
    }
}

void KEEPINRAM(AUDFill)(int16_t *stereo,int frames) {
    int has = (int)(AYMade() - played);                                             // Of the AY's : it repeats its last after them
    if (has < 0) has = 0;
    if (has > frames) has = frames;
    AYRender(stereo,frames);
    if (GET(isResetWanted)) { SET(isResetWanted,false);SET(eventOut,GET(eventIn));YMReset(); }
    if (!GET(isUsed)) { played += has;return; }
    if (GET(isLost)) _Recover();
    int done = 0;
    while (GET(eventOut) != GET(eventIn)) {
        const EVENT *e = &events[eventOut % EVENTS];
        const int32_t at = (int32_t)(e->at - played);
        if (at >= has) break;
        if (at > done) { _AddFM(stereo + done * 2,at - done);done = at; }
        YMWrite(e->reg,e->data);
        SET(eventOut,eventOut + 1);
    }
    if (frames > done) _AddFM(stereo + done * 2,frames - done);
    played += has;
}
