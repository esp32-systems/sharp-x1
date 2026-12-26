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
//      The sound is made as it is played, on core 1. What is written to the two chips is queued with its time, and each output's sample is
//      of a time that the machine has got past. If it hasn't got that far, the sound goes on as it was. If it is too far on, some is left out.
//
//      The YM2151's own samples are 62500 a second, so each of the output's is between two of them.
//

#include <string.h>
#include "common_module.h"
#include "sound_module.h"
#include "ay8910_module.h"
#include "ym2151_module.h"
#include "x1_module.h"

#define EVENTS          (8192)                                                      // A power of 2
#define BLOCK           (128)                                                       // The most made at once
#define YM_RATE         (YM_CLOCK / YM_CLOCKS_A_SAMPLE)
#define FURTHEST        (MCH_CLOCK / 12)                                            // It can be so far behind the machine,
#define NEAREST         (MCH_CLOCK / 50)                                            // and then is this far
#define AY              (0x100)                                                     // Which chip : added to the register
#define FM_FIRST        (0x20)                                                      // The YM2151's registers from here are its channels'

typedef struct { uint32_t at;uint16_t reg;uint8_t data; } EVENT;

static EVENT events[EVENTS];
static uint32_t eventIn = 0,eventOut = 0;                                           // Counts, not places
static bool isLost = false,isUsed = false,isResetWanted = false;                    // The queue was full ; the YM2151 has ever been written to
static uint8_t registers[0x110];                                                    // Both, as the Z80 has set them
static int selected = 0,selectedAY = 0;
static int64_t busyUntil = 0;
static uint32_t machineAt = 0,soundAt = 0;                                          // The low parts of the time. soundAt is what is next played
static uint32_t rate = 48000,part = 0;                                              // part : of a T-state, in rate
static uint32_t step = 0,place = 0;                                                 // 16.16, in the YM2151's samples
static int16_t left[BLOCK * 3],right[BLOCK * 3];
static int16_t last[2] = { 0,0 };                                                   // The sample before those

#define GET(v)      __atomic_load_n(&(v),__ATOMIC_ACQUIRE)
#define SET(v,n)    __atomic_store_n(&(v),n,__ATOMIC_RELEASE)

bool AUDInitialise(int sampleRate) {
    rate = sampleRate;
    AYInitialise(sampleRate,MCH_CLOCK / 2);
    YMInitialise();YMReset();
    step = ((uint64_t)YM_RATE << 16) / sampleRate;
    return true;
}

void AUDReset(void) {
    YMTimerReset();
    selected = selectedAY = 0;busyUntil = 0;
    memset(registers,0,sizeof(registers));
    SET(isResetWanted,true);
}

void KEEPINRAM(AUDAdvance)(int64_t now) { SET(machineAt,(uint32_t)now); }

// *******************************************************************************************
//
//                                    What the Z80 sees and does
//
// *******************************************************************************************

static void KEEPINRAM(_Queue)(int reg,uint8_t data,int64_t now) {
    registers[reg] = data;
    if (eventIn - GET(eventOut) >= EVENTS) { SET(isLost,true);return; }
    events[eventIn % EVENTS] = (EVENT){ now,reg,data };
    SET(eventIn,eventIn + 1);
}

void AUDSelectAY(int reg) { selectedAY = reg; }
int KEEPINRAM(AUDSelectedAY)(void) { return selectedAY; }
void KEEPINRAM(AUDWriteAY)(uint8_t data,int64_t now) { _Queue(AY + selectedAY,data,now); }
uint8_t AUDReadAY(void) {
    static const uint8_t has[16] = { 255,15,255,15,255,15,31,255,31,31,31,255,255,15,255,255 }; // Which bits there are
    return registers[AY + selectedAY] & has[selectedAY];
}

uint8_t AUDReadFM(int64_t now) { return ((now < busyUntil) ? 0x80 : 0) | YMTimerStatus(now / YM_CLOCKS_A_SAMPLE); }

void AUDWriteFM(int reg,uint8_t data,int64_t now) {
    if (reg == 0) { selected = data;return; }
    busyUntil = now + YM_BUSY_CLOCKS;                                               // (Its clock is the Z80's.)
    if (selected >= 0x10 && selected <= 0x14) { YMTimerWrite(selected,data,now / YM_CLOCKS_A_SAMPLE);return; }
    SET(isUsed,true);
    _Queue(selected,data,now);
}

// *******************************************************************************************
//
//                                         What is played
//
// *******************************************************************************************

static void KEEPINRAM(_Do)(int reg,uint8_t data) { if (reg >= AY) { AYSelect(reg - AY);AYWrite(data); } else YMWrite(reg,data); }

static void _Recover(void) {                                                        // Some was lost : all of it as it is now
    SET(isLost,false);
    SET(eventOut,GET(eventIn));
    for (int i = 0;i < 8;i++) YMWrite(8,i);
    for (int r = FM_FIRST;r < 256 && GET(isUsed);r++) YMWrite(r,registers[r]);
    for (int r = 0;r < 14;r++) _Do(AY + r,registers[AY + r]);
}

/**
 * @brief      Add the YM2151's to some of the output.
 */
static void KEEPINRAM(_AddFM)(int16_t *stereo,int frames) {
    const int wanted = (place + frames * step) >> 16;
    if (wanted > 0) YMMake(left,right,wanted);
    for (int i = 0;i < frames;i++,stereo += 2) {
        place += step;
        const int at = (int)(place >> 16) - 1,f = (place & 0xFFFF) >> 1;            // Between at and the one before it
        const int l1 = (at < 0) ? last[0] : left[at],r1 = (at < 0) ? last[1] : right[at];
        const int l0 = (at < 1) ? last[0] : left[at - 1],r0 = (at < 1) ? last[1] : right[at - 1];
        const int l = stereo[0] + l0 + (((l1 - l0) * f) >> 15),r = stereo[1] + r0 + (((r1 - r0) * f) >> 15);
        stereo[0] = (l > 32767) ? 32767 : (l < -32768) ? -32768 : l;
        stereo[1] = (r > 32767) ? 32767 : (r < -32768) ? -32768 : r;
    }
    if (wanted > 0) { last[0] = left[wanted - 1];last[1] = right[wanted - 1]; }
    place -= (uint32_t)wanted << 16;
}

static uint32_t KEEPINRAM(_Time)(int frames) {                                      // T-states for so many of the output's
    const uint64_t total = (uint64_t)frames * MCH_CLOCK + part;
    part = total % rate;
    return total / rate;
}

static void KEEPINRAM(_Make)(int16_t *stereo,int frames) {
    static uint32_t odd = 0;
    while (frames > 0) {
        const int n = (frames > BLOCK) ? BLOCK : frames;
        const uint32_t time = _Time(n) + odd;
        odd = time & 1;soundAt += time - odd;                                       // (The AY has half the Z80's clock.)
        AYRun(time >> 1);AYRender(stereo,n);
        if (GET(isUsed)) _AddFM(stereo,n);
        stereo += n * 2;frames -= n;
    }
}

void KEEPINRAM(AUDFill)(int16_t *stereo,int frames) {
    if (GET(isResetWanted)) {
        SET(isResetWanted,false);SET(eventOut,GET(eventIn));
        AYReset();YMReset();
    }
    if (GET(isLost)) _Recover();
    const uint32_t machine = GET(machineAt);
    if ((int32_t)(machine - soundAt) > FURTHEST || (int32_t)(machine - soundAt) < -FURTHEST) soundAt = machine - NEAREST;
    while (frames > 0) {
        int n = frames;
        const uint32_t before = soundAt;
        while (GET(eventOut) != GET(eventIn)) {                                     // Up to the next thing that happens
            const EVENT *e = &events[eventOut % EVENTS];
            const int32_t until = (int32_t)(e->at - soundAt);
            const int to = (until <= 0) ? 0 : (int)((int64_t)until * rate / MCH_CLOCK);
            if (to > 0) { if (to < n) n = to; break; }
            _Do(e->reg,e->data);
            SET(eventOut,eventOut + 1);
        }
        _Make(stereo,n);
        if ((int32_t)(machine - soundAt) < 0) soundAt = before;                     // The machine hasn't got there. It goes on as it was
        stereo += n * 2;frames -= n;
    }
}
