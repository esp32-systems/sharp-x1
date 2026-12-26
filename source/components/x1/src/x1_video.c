// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      x1_video.c
//      Purpose :   Turning lines into the picture, on core 1
//      Date :      26th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      The machine queues what each line has. A task on core 1 makes the display's lines from it. The PC does it at once. A line
//      the same as it was in the last frame isn't drawn.
//
//      Each dot is 2 of the display's pixels, or 4 with 40 columns, and each line is 3, so 640 x 200 is 1280 x 600. With 400 lines
//      two of them are 3 : the first, half of each, and the second. (The queue is from sam-coupe's sam_video.c.)
//

#include <string.h>
#include <stddef.h>
#include <stdlib.h>
#include "common_module.h"
#include "display_module.h"
#include "x1_module.h"
#ifndef RUNTIME
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_heap_caps.h"
#endif

#define SCALE           (3)

static volatile bool redraw = true;                                                 // The next frame, all of it
static MCHLINE *seen;                                                               // What is on the display
static uint32_t spread[256][2];                                                     // A byte's bits, each in a byte of its own, the left one first

static void *_Allocate(int size) {
    #ifdef RUNTIME
    return calloc(1,size);
    #else
    return heap_caps_calloc(1,size,MALLOC_CAP_8BIT | MALLOC_CAP_SPIRAM);
    #endif
}

static void _MakeTables(void) {
    for (int i = 0;i < 256;i++) for (int b = 0;b < 8;b++) if (i & (0x80 >> b)) spread[i][b >> 2] |= 1u << ((b & 3) * 8);
}

/**
 * @brief      What each colour of the planes, with each of the characters', is.
 */
static void _MakeColours(uint32_t *colours,const MCHLINE *l) {
    static const uint32_t parts[3] = { 0x0000FF,0xFF0000,0x00FF00 };                // Blue, red, green
    for (int i = 0;i < 64;i++) {
        const int g = i & 7,t = i >> 3;
        colours[i] = 0;
        for (int p = 0;p < 3;p++) if ((t != 0 && !(l->priority & (1 << g))) ? t & (1 << p) : l->palette[p] & (1 << g)) colours[i] |= parts[p];
    }
}

static void KEEPINRAM(_Build)(uint32_t *to,const MCHLINE *l) {
    static uint32_t colours[64];
    static uint8_t last[4] = { 0,0,0,0 };
    if (memcmp(last,&l->priority,4) != 0 || colours[7 << 3] == 0) { memcpy(last,&l->priority,4);_MakeColours(colours,l); }
    for (int x = 0;x < l->columns;x++) {
        const uint32_t *b = spread[l->graphics[0][x]],*r = spread[l->graphics[1][x]],*g = spread[l->graphics[2][x]];
        const uint32_t *tb = spread[l->text[0][x]],*tr = spread[l->text[1][x]],*tg = spread[l->text[2][x]];
        for (int half = 0;half < 2;half++) {
            uint32_t four = b[half] | (r[half] << 1) | (g[half] << 2) | (tb[half] << 3) | (tr[half] << 4) | (tg[half] << 5);
            if (l->isWide) {
                for (int i = 0;i < 4;i++,four >>= 8,to += 3) {
                    const uint32_t c = colours[four & 63];
                    to[0] = c | (c << 24);to[1] = (c >> 8) | (c << 16);to[2] = (c >> 16) | (c << 8);
                }
            } else {
                for (int i = 0;i < 2;i++,four >>= 16,to += 3) {
                    const uint32_t c = colours[four & 63],d = colours[(four >> 8) & 63];
                    to[0] = c | (c << 24);to[1] = (c >> 8) | (d << 16);to[2] = (d >> 16) | (d << 8);
                }
            }
        }
    }
}

/**
 * @brief      Draw a line, if it isn't what is there already.
 */
static void KEEPINRAM(_Do)(const MCHLINE *l) {
    static bool isEven = false;
    static MCHLINE shape;                                                           // Its columns, height and so on
    if (l->line == 0 && (l->columns != shape.columns || l->height != shape.height || l->isWide != shape.isWide || l->isHigh != shape.isHigh)) {
        shape = *l;
        DSPFillRect(0,0,DSP_WIDTH,DSP_HEIGHT,0);DSPFlush(0,DSP_HEIGHT);
        memset(seen,0xFF,MCH_LINES * sizeof(MCHLINE));
    }
    if (l->columns == 0) return;
    const bool isSame = !l->isAll && memcmp(&seen[l->line],l,offsetof(MCHLINE,isAll)) == 0;
    if (!isSame) memcpy(&seen[l->line],l,sizeof(MCHLINE));
    const int bytes = l->columns * (l->isWide ? 32 : 16) * DSP_BYTES_PER_PIXEL,left = (DSP_STRIDE - bytes) / 2 / 12 * 12;
    if (!l->isHigh) {
        const int y = (DSP_HEIGHT - l->height * SCALE) / 2 + l->line * SCALE;
        if (isSame || y < 0 || y + SCALE > DSP_HEIGHT) return;
        uint8_t *buffer = DSPRowBuffer();
        _Build((uint32_t *)(buffer + left),l);
        DSPRowOutput(buffer,left,bytes,y,SCALE);
        return;
    }
    if (!(l->line & 1)) { isEven = isSame;return; }                                 // Two at once
    const int y = (DSP_HEIGHT - l->height * SCALE / 2) / 2 + (l->line >> 1) * SCALE;
    if ((isSame && isEven) || y < 0 || y + SCALE > DSP_HEIGHT) return;
    static uint32_t first[DSP_STRIDE / 4],second[DSP_STRIDE / 4];
    const MCHLINE *above = &seen[l->line - 1];
    _Build(first,(above->columns == l->columns && above->isWide == l->isWide) ? above : l); // (It may have changed between them.)
    _Build(second,l);
    uint8_t *buffer = DSPRowBuffer();
    memcpy(buffer + left,first,bytes);
    DSPRowOutput(buffer,left,bytes,y,1);
    buffer = DSPRowBuffer();
    memcpy(buffer + left,second,bytes);
    DSPRowOutput(buffer,left,bytes,y + 2,1);
    buffer = DSPRowBuffer();
    uint32_t *to = (uint32_t *)(buffer + left);
    for (int i = 0;i < bytes / 4;i++) to[i] = ((second[i] >> 1) & 0x7F7F7F7F) + ((first[i] >> 1) & 0x7F7F7F7F);
    DSPRowOutput(buffer,left,bytes,y + 1,1);
}

// *******************************************************************************************
//
//                                          The queue
//
// *******************************************************************************************

#ifdef RUNTIME

static bool _QueueInitialise(void) { return true; }
void VIDLine(const MCHLINE *l) { _Do(l); }
void VIDFrame(void) { }
bool VIDReady(void) { return true; }
void VIDFlush(void) { }

#else

#define JOBS            (512)                                                       // More than a frame, and a power of 2
#define MOST_LEFT       (64)                                                        // Of the last frame, for another to be drawn
#define WAKE_AT         (8)                                                         // Waking the task costs more than queueing.
#define VIDEO_CORE      (1)
#define VIDEO_PRIORITY  (3)                                                         // Below the sound's and USB's

static MCHLINE *jobs;
static uint32_t added = 0,taken = 0;                                                // Ever
static bool sleeping = false;
static TaskHandle_t task = NULL;

#define GET(v)      __atomic_load_n(&(v),__ATOMIC_SEQ_CST)
#define SET(v,n)    __atomic_store_n(&(v),n,__ATOMIC_SEQ_CST)

static void KEEPINRAM(_Task)(void *arg) {
    while (true) {
        while (taken != GET(added)) { _Do(&jobs[taken % JOBS]);SET(taken,taken + 1); }
        SET(sleeping,true);                                                         // None : sleep, unless one came just now
        if (taken == GET(added)) ulTaskNotifyTake(pdTRUE,portMAX_DELAY);
        SET(sleeping,false);
    }
}

static void KEEPINRAM(_Wake)(void) { if (GET(sleeping)) xTaskNotifyGive(task); }

void KEEPINRAM(VIDLine)(const MCHLINE *l) {
    if (added - GET(taken) >= JOBS) { _Wake();while (added - GET(taken) >= JOBS) { } }
    memcpy(&jobs[added % JOBS],l,sizeof(MCHLINE));
    SET(added,added + 1);
    if (added - GET(taken) >= WAKE_AT) _Wake();
}

void KEEPINRAM(VIDFrame)(void) { if (added != GET(taken)) _Wake(); }

bool KEEPINRAM(VIDReady)(void) { return added - GET(taken) < MOST_LEFT; }

/**
 * @brief      Wait until everything queued is drawn, as the frame buffer is wanted.
 */
void VIDFlush(void) {
    if (xTaskGetCurrentTaskHandle() == task) return;                                // (It is the drawing that wants it.)
    _Wake();
    while (GET(taken) != GET(added)) vTaskDelay(1);
}

static bool _QueueInitialise(void) {
    jobs = _Allocate(JOBS * sizeof(MCHLINE));
    if (jobs == NULL) return false;
    xTaskCreatePinnedToCore(_Task,"video",4096,NULL,VIDEO_PRIORITY,&task,VIDEO_CORE);
    DSPSetWait(VIDFlush);
    return true;
}

#endif

bool VIDInitialise(void) {
    seen = _Allocate(MCH_LINES * sizeof(MCHLINE));
    _MakeTables();
    return seen != NULL && _QueueInitialise();
}

void VIDRedraw(void) { redraw = true; }
bool VIDTakeRedraw(void) { const bool was = redraw;redraw = false;return was; }
