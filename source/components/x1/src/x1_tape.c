// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      x1_tape.c
//      Purpose :   Tapes : .tap
//      Date :      26th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      A file is the sound, one bit for each sample, the top one of a byte first. New ones start :
//
//          00 "TAPE"   1A 10 if it can't be written    1C samples a second     20 how many     24 where it was stopped     28 them
//
//      and old ones have only how many there are in a second. A .wav is changed to this as it is read, and isn't written.
//
//      The computer presses the buttons itself (x1_sub.c). It can also go on, or back, to a gap of silence.
//

#include <string.h>
#include <stdlib.h>
#include "common_module.h"
#include "storage_module.h"
#include "x1_module.h"
#ifndef RUNTIME
#include "esp_heap_caps.h"
#endif

#define MOST            (4 * 1024 * 1024)                                           // The biggest file
#define NEW_HEADER      (0x28)
#define QUIET_FRAMES    (50)                                                        // After it is written, before it is saved
#define WIND            (30)                                                        // How much faster on and back are
#define LONGEST_WAVE    (500)                                                       // As parts of a second
#define GAP_SECONDS     (1)                                                         // Silence that is between two programs, at least
#define CLICK_US        (50)                                                        // A real one is 125 at least
#define MIDDLE_US       (187)                                                       // Between a short one and a long one
#define COPIED_RATE     (16000)                                                     // Samples a second : it is a copy of a real tape
#define USUAL_RATE      (8000)
#define WAV_BLOCK       (16384)

typedef enum { CMD_EJECT,CMD_STOP,CMD_PLAY,CMD_ON,CMD_BACK,CMD_NEXT,CMD_LAST,CMD_RECORD = 10 } CMD;

static uint8_t *tape = NULL;                                                        // The file, as it is or would be
static int header = 0,space = 0;                                                    // Before the sound, and how much memory there is
static int64_t bits = 0;                                                            // Samples there are
static int rate = 8000;                                                             // A second
static char where[FS_MAXFILENAMESIZE+1] = "";
static bool isOnStorage = false,isChanged = false,isProtected = false;
static int quiet = 0,isFast = 1;
static int command = CMD_STOP;
static bool hasStopped = false,output = false;
static int64_t at = 0,startedAt = 0,startedClock = 0;                               // Which sample, and what it was when the button was pressed

static void *_Allocate(int size) {
    #ifdef RUNTIME
    return calloc(1,size);
    #else
    return heap_caps_calloc(1,size,MALLOC_CAP_8BIT | MALLOC_CAP_SPIRAM);
    #endif
}

static inline uint32_t _Long(const uint8_t *p) { return p[0] | (p[1] << 8) | (p[2] << 16) | ((uint32_t)p[3] << 24); }
static inline void _PutLong(uint8_t *p,uint32_t n) { for (int i = 0;i < 4;i++) p[i] = n >> (i * 8); }
static inline bool _Bit(int64_t n) { return (tape[header + (n >> 3)] >> (7 - (n & 7))) & 1; }

static void _Press(int new,int64_t now) { command = new;startedAt = at;startedClock = now; }

static void _Stop(void) { if (command != CMD_STOP) { command = CMD_STOP;hasStopped = true; } }

/**
 * @brief      Move the tape to where it is now, and write what has been sent.
 */
/**
 * @brief      Record so many samples of what the computer is sending.
 */
static void KEEPINRAM(_Record)(int64_t count) {
    const int64_t most = (int64_t)(space - header) * 8;
    for (;count > 0 && at < most;count--,at++) {
        uint8_t *p = &tape[header + (at >> 3)];
        const uint8_t bit = 0x80 >> (at & 7);
        *p = output ? *p | bit : *p & ~bit;
    }
    if (at > bits) bits = at;
    isChanged = true;quiet = 0;
    if (at >= most) _Stop();
}

static void KEEPINRAM(_Run)(int64_t now) {
    if (tape == NULL || command == CMD_STOP || command == CMD_EJECT) return;
    int64_t moved = (now - startedClock) * rate / MCH_CLOCK;
    if (command == CMD_RECORD) {                                                    // Only silence : TAPWrite() does waves
        if (now - startedClock < MCH_CLOCK / LONGEST_WAVE) return;
        startedClock += moved * MCH_CLOCK / rate;
        _Record(moved);
        return;
    }
    if (command == CMD_PLAY) {
        at = startedAt + moved;
        if (at >= bits) { at = bits;_Stop(); }
        return;
    }
    const bool isBack = command == CMD_BACK || command == CMD_LAST,isToGap = command >= CMD_NEXT;
    const int64_t to = isBack ? startedAt - moved * WIND : startedAt + moved * WIND;
    static int same = 0;                                                            // For how long it has been silent
    if (at == startedAt) same = 0;
    while (at != to) {
        if (isBack ? at <= 0 : at >= bits) { _Stop();return; }
        at += isBack ? -1 : 1;
        if (!isToGap || at <= 0 || at >= bits) continue;
        if (_Bit(at) == _Bit(at - 1)) { same++;continue; }
        const bool isGap = same > GAP_SECONDS * rate;
        same = 0;
        if (isGap && llabs(at - startedAt) > 2 * GAP_SECONDS * rate) { _Stop();return; }
    }
}

// *******************************************************************************************
//
//                                    What the 80C49 and 8255 do
//
// *******************************************************************************************

void TAPCommand(int new,int64_t now) {
    _Run(now);
    if (tape != NULL && command == CMD_RECORD) {                                    // Silence after it, which a tape would have
        TAPWrite(0,now);
        _Record(rate * (GAP_SECONDS + 1));
    }
    if (tape == NULL) { if (new == CMD_STOP) hasStopped = true; return; }
    if (new == CMD_EJECT || new == CMD_STOP) { command = CMD_PLAY;_Stop();return; }
    if (new == CMD_RECORD && isProtected) return;
    if ((new >= CMD_PLAY && new <= CMD_LAST) || new == CMD_RECORD) _Press(new,now);
}

int TAPStatus(void) { _Run(MCHNow());return command; }
bool TAPTakeBreak(void) { const bool was = hasStopped;hasStopped = false;return was; }
bool TAPIsIn(void) { return tape != NULL; }
bool TAPAtEnd(void) { _Run(MCHNow());return tape == NULL || at >= bits; }
bool TAPIsTurning(void) { return tape != NULL && command >= CMD_PLAY; }

uint8_t KEEPINRAM(TAPRead)(int64_t now) {
    if (tape == NULL || command != CMD_PLAY) return 0;
    _Run(now);
    return (at < bits && _Bit(at)) ? 1 : 0;
}

/**
 * @brief      What is sent to the tape changes. Each half of a wave is made a whole number of samples, the nearest, as one is only one or two.
 */
void TAPWrite(int bit,int64_t now) {
    if (tape != NULL && command == CMD_RECORD) {
        const int64_t count = ((now - startedClock) * rate + MCH_CLOCK / 2) / MCH_CLOCK;
        startedClock = now;
        _Record((count < 1) ? 1 : count);
    }
    output = bit;
}

// *******************************************************************************************
//
//                                      Putting one in
//
// *******************************************************************************************

const char *TAPWhere(void) { return where; }
int TAPPosition(void) { return (bits == 0) ? 0 : (int)(at * 100 / bits); }
void TAPRewind(void) { at = 0;_Press(command,MCHNow()); }
void TAPReset(void) { command = CMD_STOP;hasStopped = output = false; }
void TAPSetFast(int on) { isFast = on; }
int TAPGetFast(void) { return isFast; }

static void _Remove(void) { TAPSave();free(tape);tape = NULL;bits = at = 0;where[0] = '\0';isOnStorage = isChanged = false;TAPReset(); }

/**
 * @brief      How long it is at one level from here, without clicks.
 */
static int64_t _Length(int64_t from,int click) {
    const bool level = _Bit(from);
    int64_t i = from + 1;
    while (i < bits) {
        if ((i & 7) == 0 && i + 8 <= bits && tape[header + (i >> 3)] == (level ? 0xFF : 0x00)) { i += 8;continue; }
        if (_Bit(i) == level) { i++;continue; }
        int64_t end = i;                                                            // For how long is it the other ?
        while (end < bits && end - i <= click && _Bit(end) != level) end++;
        if (end - i > click || end == bits) break;
        i = end;
    }
    return i - from;
}

static int64_t _Put(int64_t to,bool level,int64_t count) {
    for (;count > 0;count--,to++) {
        uint8_t *p = &tape[header + (to >> 3)];
        const uint8_t bit = 0x80 >> (to & 7);
        *p = level ? *p | bit : *p & ~bit;
    }
    return to;
}

/**
 * @brief      One that was copied from a real tape has clicks, and waves of all lengths about the 125 and 250us that they should be, where
 *             the computer looks 135us after each rises. So make them right, at the usual rate. It gets shorter, so it can be done in its place.
 *
 *             A bit is two that are the same, high and low. Which is first depends on what copied it : it is whichever makes the most the same.
 *             Both together say what the bit is, which is surer than one.
 */
static void _MakeRight(void) {
    const int click = (int)((int64_t)rate * CLICK_US / 1000000),middle = (int)((int64_t)rate * MIDDLE_US / 1000000),most = middle * 5 / 2;
    int64_t to = 0,last = 0,different[2] = { 0,0 };
    for (int64_t i = 0;i < bits && i < (int64_t)rate * 100;) {                      // Of a pair that starts low, and high
        const int64_t n = _Length(i,click);
        if (n < most && last < most && last > 0) different[_Bit(i) ? 0 : 1] += llabs(n - last);
        last = n;i += n;
    }
    const bool first = different[1] < different[0];
    for (int64_t i = 0;i < bits;) {
        const bool level = _Bit(i);
        const int64_t n = _Length(i,click),next = (i + n < bits) ? _Length(i + n,click) : 0;
        if (level == first && n < most && next > 0 && next < most) {
            const int each = (n + next < middle * 2) ? 1 : 2;
            to = _Put(_Put(to,level,each),!level,each);
            i += n + next;
        } else {
            to = _Put(to,level,(n < middle) ? 1 : (n < most) ? 2 : n * USUAL_RATE / rate);
            i += n;
        }
    }
    bits = to;rate = USUAL_RATE;isProtected = true;                                 // (The file isn't this.)
}

/**
 * @brief      A file that has been read is the tape now.
 */
static bool _Use(const char *name,uint8_t *data,int size,int most) {
    bool isNew = size >= NEW_HEADER && memcmp(data,"TAPE",4) == 0;
    if (size == 0) {                                                                // A new tape
        memset(data,0,NEW_HEADER);memcpy(data,"TAPE",4);_PutLong(data + 0x1C,USUAL_RATE);
        size = NEW_HEADER;isNew = true;
    }
    if (size < 5) return false;
    const int r = _Long(data + (isNew ? 0x1C : 0));
    if (r < 2000 || r > 100000) return false;
    _Remove();
    tape = data;space = most;rate = r;
    header = isNew ? NEW_HEADER : 4;
    bits = (int64_t)(size - header) * 8;
    if (isNew && _Long(data + 0x20) != 0 && _Long(data + 0x20) < bits) bits = _Long(data + 0x20);
    isProtected = isNew && data[0x1A] != 0;
    if (rate >= COPIED_RATE) _MakeRight();
    snprintf(where,sizeof(where),"%s",name);
    TAPReset();TAPRewind();
    return true;
}

bool TAPInsertData(const char *name,const uint8_t *data,int size) {
    if (size > MOST) return false;
    uint8_t *copy = _Allocate(MOST);
    if (copy == NULL) return false;
    memcpy(copy,data,size);
    if (_Use(name,copy,size,MOST)) return true;
    free(copy);
    return false;
}

/**
 * @brief      A .wav : each sample is 1 if it is above the middle.
 *
 * @return     How big it is as a .tap, or 0
 */
static int _ReadWAV(int32_t h,uint8_t *to) {
    static uint8_t block[WAV_BLOCK];
    if (FSSeek(h,0) < 0 || FSRead(h,block,WAV_BLOCK) < 64) return 0;
    int from = 12,channels = 1,size = 1;
    while (memcmp(block + from,"data",4) != 0) {
        if (memcmp(block + from,"fmt ",4) == 0) { channels = block[from + 10];_PutLong(to + 0x1C,_Long(block + from + 12));size = block[from + 22] / 8; }
        const uint32_t next = _Long(block + from + 4) + 8;
        if (next > WAV_BLOCK || (from += next) > WAV_BLOCK - 64) return 0;
    }
    const int each = channels * size;
    if (each < 1 || each > 16 || FSSeek(h,from + 8) < 0) return 0;
    int64_t n = 0;
    int got;
    while ((got = FSRead(h,block,WAV_BLOCK / each * each)) > 0) {
        for (int i = 0;i + each <= got && n < (int64_t)(MOST - NEW_HEADER) * 8;i += each,n++) {
            const int v = (size == 1) ? block[i] - 128 : (int8_t)block[i + size - 1];
            if (v > 0) to[NEW_HEADER + (n >> 3)] |= 0x80 >> (n & 7);
        }
    }
    memcpy(to,"TAPE",4);to[0x1A] = 0x10;_PutLong(to + 0x20,n);
    return NEW_HEADER + (int)((n + 7) >> 3);
}

bool TAPInsert(const char *name) {
    if (name[0] == '\0') { _Remove();return true; }
    char path[FS_MAXFILENAMESIZE+1];
    snprintf(path,sizeof(path),"%s",name);
    const int32_t h = FSOpenMode(path,FSMODE_READ);
    if (h < 0) return false;
    uint8_t *data = _Allocate(MOST);
    int32_t size = (data == NULL) ? -1 : FSRead(h,data,MOST);
    if (size > 64 && memcmp(data,"RIFF",4) == 0) { memset(data,0,MOST);size = _ReadWAV(h,data); }
    FSClose(h);
    const bool ok = data != NULL && size >= 0 && _Use(path,data,size,MOST);
    if (!ok) { free(data);return false; }
    isOnStorage = true;
    return true;
}

void TAPSave(void) {
    if (!isChanged || !isOnStorage || tape == NULL) return;
    isChanged = false;
    if (header == NEW_HEADER) _PutLong(tape + 0x20,bits);
    const int32_t h = FSOpenMode(where,FSMODE_WRITE | FSMODE_CREATE);
    if (h < 0) { LOG("Can't write %s",where);return; }
    const int size = header + (int)((bits + 7) >> 3);
    if (FSWrite(h,tape,size) != size) LOG("Can't write all of %s",where);
    FSClose(h);
}

void TAPUpdate(void) { _Run(MCHNow());if (isChanged && ++quiet >= QUIET_FRAMES) TAPSave(); }
