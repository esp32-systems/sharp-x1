// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      x1_machine.c
//      Purpose :   Memory, the ports, and running a frame
//      Date :      26th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      The Z80 is built in here, with its memory and ports. All 64K is RAM, but the IPL can be read at 0000 to 7FFF. Everything else is
//      a port, and they have 16 bits :
//
//          0E00 0E03   A ROM that is plugged in                1900    The 80C49 : x1_sub.c
//          0FF8-0FFF   The disk controller                     1A00-3  The 8255
//          1000-12FF   The palette : blue, red, green          1B00    The AY's data, and 1C00 its register
//          1300        Which colours are in front              1D00    The IPL can be read, and 1E00 the RAM
//          1400-17FF   Shapes : the ROM's, blue, red, green    1F80-   The turbo's
//          1800 1801   The 6845                                2000    The characters' attributes
//          4000 8000 C000  Blue, red and green                 3000    The characters, and 3800 the turbo's kanji
//
//      A fall of the 8255's bit C5 makes all writes go to two or three planes at once, until anything is read.
//
//      A character's shape is read and written for the one that the 6845 has got to.
//

#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "common_module.h"
#include "x1_module.h"
#include "x1_local.h"
#include "ym2151_module.h"
#ifdef CPU_DEBUGGER
#include "z80_debugger.h"
#endif
#ifndef RUNTIME
#include "esp_heap_caps.h"
#endif

#define PAGE            (0x1000)
#define TURBO_MOST      (32)
#define PLANE           (0x4000)
#define PORT_LATE       (8)                                                         // T-states from an instruction's start to its port
#define LINE_PART       (256)                                                       // A line's length is in these parts of a T-state
#define FEWEST_LINES    (180)
#define MOST_LINES      (600)

static const char *names[MCH_MODELS] = { "X1","X1 turbo" };
static ROMFILE *roms = NULL;
static int model = X1_PLAIN,nextModel = X1_PLAIN;
static bool isTurbo = false;

static uint8_t *ram,*ipl,*attributes,*characters,*shapes,*graphics,*nowhere;        // 64K, 32K, 2K, 4K (then kanji), 6K, 96K
static const uint8_t *font8,*font16,*kanji;
static uint8_t *readPage[16];
static const uint8_t *codePage[16];
static bool isIPL = true;

static uint8_t crtc[32];                                                            // The 6845
static int crtcSelected = 0;
static int columns,start,across,down,raster;                                        // Shown, where from, all across, rows shown, lines in one
static int frameLines = 258,shownLines = 200;
static uint32_t lineParts = 250 * LINE_PART;
int mchFrameTime = 16000;

static uint8_t palette[3],priority = 0;                                             // Blue, red, green
static uint8_t portA = 0,portC = 0;                                                           // The 8255's
static bool isTogether = false;                                                     // All planes are written
static uint8_t screenMode = 0;                                                      // The turbo's 1FD0
static uint8_t *planes;                                                             // The bank that is used
static bool hasFM = true;                                                           // The FM board

static FDC fdc;
static uint8_t fdcControl = 0;
static bool isHighMonitor = true;                                                   // One that has 400 lines
static int64_t lineStart = 0;                                                       // T-states, ever
static uint32_t linePart = 0;
static int lineLength = 250;
static uint32_t base = 0;                                                           // The time that the Z80 was started at, in the line
static int lineNow = 0,rate = 1;                                                    // rate : the Z80's T-states in each, with turbo
static bool turbo = false;
static int turboRate = 1;
static uint32_t frame = 0;

//
//      When things were last written, as how many frames had been drawn. A line is only worked out again if something in it has been since.
//
#define PART            (4)                                                         // Bits of a video address that share one
static uint32_t drawn = 1;
static uint32_t textWritten[0x800 >> PART],graphicsWritten[PLANE >> PART];
static uint32_t shapesWritten = 0,settingsWritten = 0,flashed = 0;
static uint32_t lineDrawn[MCH_LINES];                                               // For each line : when, and what it has
static uint8_t lineHas[MCH_LINES];
enum { HAS_SHAPES = 1,HAS_FLASHING = 2 };

static inline int KEEPINRAM(_Time)(void) { return (int)base + ((rate == 1) ? z80.elapsed : z80.elapsed / rate); } // In the line
int64_t KEEPINRAM(MCHNow)(void) { return lineStart + _Time(); }
int64_t MCHClock(void) { return lineStart; }
int MCHLineNow(void) { return lineNow; }
FDC *MCHDisks(void) { return &fdc; }

// *******************************************************************************************
//
//                                          Memory
//
// *******************************************************************************************

static void _Map(void) {
    for (int p = 0;p < 16;p++) codePage[p] = readPage[p] = (isIPL && p < 8) ? ipl + p * PAGE : ram + p * PAGE;
}

uint8_t MCHPeek(uint16_t a) { return readPage[a >> 12][a & 0xFFF]; }
void MCHPoke(uint16_t a,uint8_t data) { ram[a] = data; }

// *******************************************************************************************
//
//                                         The 6845
//
// *******************************************************************************************

/**
 * @brief      Work out its times. The clock for the dots is 42.95MHz, divided by 3 or 6, or by 2 or 4 with the turbo's 400 lines.
 */
static void _SetTimes(void) {
    settingsWritten = drawn;
    const bool isFast = (screenMode & 1) != 0,isWide = (portC & 0x40) != 0;
    const double dots = 42954545.0 / (isFast ? 2 : 3) / (isWide ? 2 : 1);
    across = crtc[0] + 1;columns = crtc[1];down = crtc[6];raster = (crtc[9] & 31) + 1;
    start = ((crtc[12] & 0x3F) << 8) | crtc[13];
    lineParts = across * 8 / dots * MCH_CLOCK * LINE_PART;
    if (lineParts < 100 * LINE_PART) lineParts = 100 * LINE_PART;                   // (It is being set.)
    if (lineParts > 600 * LINE_PART) lineParts = 600 * LINE_PART;
    frameLines = ((crtc[4] & 127) + 1) * raster + (crtc[5] & 31);
    if (frameLines < FEWEST_LINES) frameLines = FEWEST_LINES;
    if (frameLines > MOST_LINES) frameLines = MOST_LINES;
    shownLines = down * raster;
    mchFrameTime = (int)((int64_t)lineParts * frameLines / LINE_PART / (MCH_CLOCK / 1000000));
}

static void _CRTCWrite(uint8_t data) {
    if (crtc[crtcSelected] == data) return;
    crtc[crtcSelected] = data;
    _SetTimes();
}

/**
 * @brief      The character that is being drawn now, or would be if the blanking was. And which of its lines it is.
 */
static int KEEPINRAM(_Beam)(int *line) {
    int t = _Time() + PORT_LATE,l = lineNow;
    if (t >= lineLength) { t -= lineLength;l++; }
    *line = l % raster;
    return (start + l / raster * columns + t * across / lineLength) & 0x7FF;
}

// *******************************************************************************************
//
//                                         The shapes
//
// *******************************************************************************************

/**
 * @brief      The turbo's quick way : for a character that is in one of these places, whichever has the right attribute.
 */
static int _FindPlace(bool isShape) {
    static const uint16_t places[4] = { 0x7FF,0x3FF,0x5FF,0x1FF };
    for (int i = 0;i < 4;i++) if (((attributes[places[i]] & 0x20) != 0) == isShape) return places[i];
    return 0x3FF;
}

static uint8_t _ReadShape(uint16_t port) {
    const int plane = (port >> 8) & 3;
    int line;
    if (isTurbo && (screenMode & 0x20)) {
        const int at = _FindPlace(plane != 0);
        if (plane != 0) return shapes[(plane - 1) * 0x800 + characters[at] * 8 + ((port >> 1) & 7)];
        const int k = characters[0x800 + at];
        if (kanji == NULL) return 0xFF;
        if (k & 0x80) return kanji[((characters[at] | ((k & 31) << 8)) * 32 + ((k & 0x40) ? 16 : 0) + (port & 15)) & 0x1FFFF];
        return font16[characters[at] * 16 + (port & 15)];
    }
    const int at = characters[_Beam(&line)];
    return (plane == 0) ? font8[at * 8 + (line & 7)] : shapes[(plane - 1) * 0x800 + at * 8 + (line & 7)];
}

static void _WriteShape(uint16_t port,uint8_t data) {
    const int plane = (port >> 8) & 3;
    int line;
    if (plane == 0) return;
    shapesWritten = drawn;
    if (isTurbo && (screenMode & 0x20)) shapes[(plane - 1) * 0x800 + characters[_FindPlace(true)] * 8 + ((port >> 1) & 7)] = data;
    else {
        const int at = characters[_Beam(&line)];
        shapes[(plane - 1) * 0x800 + at * 8 + (line & 7)] = data;
    }
}

// *******************************************************************************************
//
//                                    Interrupts, and the 8255
//
// *******************************************************************************************

void MCHKeyInterrupt(int vector) { INTRequest(INT_KEY,vector); }

static inline int64_t _DiskTime(void) { return MCHNow() / (MCH_CLOCK / 1000000); }
bool KEEPINRAM(DSKRequest)(void) { FDCRun(&fdc,_DiskTime());return fdc.request; }
int64_t KEEPINRAM(DSKNext)(void) {
    const int64_t next = FDCNext(&fdc);
    return (next > INT64_MAX / 8) ? INT64_MAX : (next + 1) * (MCH_CLOCK / 1000000);
}
const uint8_t *MCHKanji(void) { return kanji; }
void KEEPINRAM(MCHTakeTime)(int cycles) { base += cycles; }

static uint8_t KEEPINRAM(_ReadPortB)(void) {
    int l = lineNow;
    if (_Time() + PORT_LATE >= lineLength) l++;
    const bool isShown = l < shownLines || l >= frameLines;                         // (The next frame's first)
    const bool isSync = l >= crtc[7] * raster && l < crtc[7] * raster + 8;
    return (isShown ? 0x80 : 0) | (SUBHasData() ? 0 : 0x20) | (isIPL ? 0 : 0x10) | (isSync ? 0x04 : 0) | (TAPRead(MCHNow()) ? 0x02 : 0) | (TAPTakeBreak() ? 0 : 0x01);
}

static void _WritePortC(uint8_t data) {
    if ((portC & 0x20) && !(data & 0x20)) isTogether = true;
    if ((portC ^ data) & 1) TAPWrite(data & 1,MCHNow());
    const bool isOther = ((portC ^ data) & 0x40) != 0;
    portC = data;
    if (isOther) _SetTimes();
}

// *******************************************************************************************
//
//                                          The ports
//
// *******************************************************************************************

uint8_t MCHVideo(uint16_t port) {
    if (port >= 0x4000) return planes[port - 0x4000];
    if (port >= 0x3000) return characters[(port & 0x7FF) | (isTurbo ? port & 0x800 : 0)];
    return (port >= 0x2000) ? attributes[port & 0x7FF] : 0xFF;
}

static uint8_t _ReadTurbo(uint16_t port) {
    if (port < 0x1F90) return DMARead();
    if (port < 0x1F94) return SIORead(port & 3);
    if ((port & 0xFFFC) == 0x1FA0) return CTCRead(CTC_TURBO,port & 3,MCHNow());
    if (port >= 0x1FF0) return (isHighMonitor ? 0xF0 : 0xF1) | (fdc.disk[0].isHigh ? 0x04 : 0); // Its switches : bit 0 is 0 for a monitor of 400 lines. Bits 1-3, what disks it starts from, are as the one that's in
    return 0xFF;
}

static void _WriteTurbo(uint16_t port,uint8_t data) {
    if (port >= 0x1F80 && port < 0x1F90) DMAWrite(data);
    if ((port & 0xFFFC) == 0x1F90) SIOWrite(port & 3,data);
    if ((port & 0xFFFC) == 0x1FA0) CTCWrite(CTC_TURBO,port & 3,data,MCHNow());
    if ((port & 0xFFF0) == 0x1FD0 && data != screenMode) { screenMode = data;planes = graphics + ((data & 0x10) ? 3 * PLANE : 0);_SetTimes(); }
}

static uint8_t KEEPINRAM(_In)(uint16_t port) {
    isTogether = false;
    if (port >= 0x2000) return MCHVideo(port);
    if (port < 0x1000) {
        if ((port & 0xFFF8) == 0x700 && hasFM) return (port & 4) ? CTCRead(CTC_FM,port & 3,MCHNow()) : (port & 2) ? 0xFF : AUDReadFM(MCHNow());
        if ((port & 0xFFFE) == 0xE80 && kanji != NULL) return KANRead(port & 1);
        if (port >= 0xFF8 && port < 0xFFC) return FDCRead(&fdc,port & 3,MCHNow() / (MCH_CLOCK / 1000000));
        if (port == 0xFFC) fdc.isSingle = true;
        if (port == 0xFFD) fdc.isSingle = false;
        if (port >= 0xFFE && port < 0x1000 && isTurbo) fdc.isHigh = port == 0xFFE;
        return 0xFF;
    }
    switch((port >> 8) & 15) {
        case 4: case 5: case 6: case 7:
                    return _ReadShape(port);
        case 8:     return (port & 1) && crtcSelected >= 12 && crtcSelected < 18 ? crtc[crtcSelected] : 0xFF;
        case 9:     return SUBRead();
        case 10:    return ((port & 3) == 1) ? _ReadPortB() : ((port & 3) == 2) ? portC : ((port & 3) == 0) ? portA : 0xFF; // (A is what was written.)
        case 11:    { const int r = AUDSelectedAY();return (r >= 14) ? KEYJoystick(r - 14) : AUDReadAY(); }
        case 15:    return isTurbo ? _ReadTurbo(port) : 0xFF;
    }
    return 0xFF;
}

static void KEEPINRAM(_Out)(uint16_t port,uint8_t data) {
    if (isTogether) {
        const int a = port & (PLANE - 1),which = port >> 14;
        graphicsWritten[a >> PART] = drawn;                       // 0 is all, and the others leave one out.
        if (which != 1) planes[a] = data;
        if (which != 2) planes[a + PLANE] = data;
        if (which != 3) planes[a + 2 * PLANE] = data;
        return;
    }
    if (port >= 0x4000) { planes[port - 0x4000] = data;graphicsWritten[(port & (PLANE - 1)) >> PART] = drawn;return; }
    if (port >= 0x2000) textWritten[(port & 0x7FF) >> PART] = drawn;
    if (port >= 0x3000) { characters[(port & 0x7FF) | (isTurbo ? port & 0x800 : 0)] = data;return; }
    if (port >= 0x2000) { attributes[port & 0x7FF] = data;return; }
    if (port < 0x1000) {
        if ((port & 0xFFF8) == 0x700 && hasFM) {
            if (port & 4) CTCWrite(CTC_FM,port & 3,data,MCHNow()); else if (!(port & 2)) AUDWriteFM(port & 1,data,MCHNow());
        }
        if ((port & 0xFFFC) == 0xE80) KANWrite(port & 3,data);
        if (port >= 0xFF8 && port < 0xFFC) FDCWrite(&fdc,port & 3,data,MCHNow() / (MCH_CLOCK / 1000000));
        if (port == 0xFFC) { FDCRun(&fdc,MCHNow() / (MCH_CLOCK / 1000000));fdc.drive = data & 3;fdc.side = (data >> 4) & 1;fdcControl = data; }
        return;
    }
    switch((port >> 8) & 15) {
        case 0: case 1: case 2:
                    if (palette[(port >> 8) & 3] != data) settingsWritten = drawn;
                    palette[(port >> 8) & 3] = data;break;
        case 3:     if (priority != data) settingsWritten = drawn;
                    priority = data;break;
        case 4: case 5: case 6: case 7:
                    _WriteShape(port,data);break;
        case 8:     if (port & 1) _CRTCWrite(data); else crtcSelected = data & 31;
                    break;
        case 9:     SUBWrite(data);break;
        case 10:
            if ((port & 3) == 0) portA = data;
            if ((port & 3) == 2) _WritePortC(data);
            if ((port & 3) == 3 && (data & 0x80)) { portA = 0;_WritePortC(0); }      // Its mode : all are 0.
            if ((port & 3) == 3 && !(data & 0x80)) _WritePortC((data & 1) ? portC | (1 << ((data >> 1) & 7)) : portC & ~(1 << ((data >> 1) & 7)));
            break;
        case 11:    AUDWriteAY(data,MCHNow());break;
        case 12:    AUDSelectAY(data & 15);break;
        case 13:    isIPL = true;_Map();break;
        case 14:    isIPL = false;_Map();break;
        case 15:    if (isTurbo) _WriteTurbo(port,data);
                    break;
    }
}

uint8_t MCHIn(uint16_t port) { return _In(port); }
void MCHOut(uint16_t port,uint8_t data) { _Out(port,data); }

// *******************************************************************************************
//
//                                          The Z80
//
// *******************************************************************************************

#define Z80_READ(a)         (readPage[(uint16_t)(a) >> 12][(a) & 0xFFF])
#define Z80_FETCH(a)        Z80_READ(a)
#define Z80_M1(a)           Z80_READ(a)
#define Z80_WRITE(a,d)      (ram[(uint16_t)(a)] = (d))
#define Z80_IN(p)           _In(p)
#define Z80_OUT(p,d)        _Out(p,d)
#define Z80_NEXTREG(r,d)    ((void)(d))                                             // (There is none.)
#define Z80_RETN()          { }
#define Z80_RETI()          INTReturn()
#define Z80_IM()            { }
#define Z80_ACKNOWLEDGE()   INTAcknowledge()
#define Z80_TRAPS           (0)
#define Z80_PAGES(p)        (codePage[p] - (p) * PAGE)
#define Z80_PAGE_SHIFT      (12)
#include "z80_execute.h"

#ifdef CPU_DEBUGGER
int Z80Execute(int cycles) { return DBGExecute(cycles); }

static void _DebugInfo(int line,char *buffer) {
    if (line == 0) sprintf(buffer,"PG\t%s",isIPL ? "IPL" : "RAM");
    if (line == 1) sprintf(buffer,"LN\t%d",lineNow);
}
static void _DebugReset(void) { MCHPressReset(); }
#endif

// *******************************************************************************************
//
//                                    Reset, and a frame
//
// *******************************************************************************************

static uint8_t *_Allocate(int size,bool isFast) {
    #ifdef RUNTIME
    return calloc(1,size);
    #else
    uint8_t *p = isFast ? heap_caps_calloc(1,size,MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL) : NULL;
    return (p != NULL) ? p : heap_caps_calloc(1,size,MALLOC_CAP_8BIT | MALLOC_CAP_SPIRAM);
    #endif
}

bool MCHInitialise(void) {
    ram = _Allocate(0x10000,true);ipl = _Allocate(0x8000,false);
    attributes = _Allocate(0x800,true);characters = _Allocate(0x1000,true);shapes = _Allocate(0x1800,true);
    graphics = _Allocate(6 * PLANE,false);nowhere = _Allocate(0x1000,false);
    if (ram == NULL || ipl == NULL || attributes == NULL || characters == NULL || shapes == NULL || graphics == NULL || nowhere == NULL) return false;
    planes = graphics;font8 = font16 = nowhere;
    #ifdef CPU_DEBUGGER
    DBGSetMachine(MCHPeek,_DebugInfo,_DebugReset);
    #endif
    return VIDInitialise();
}

static const int needs[MCH_MODELS][3] = { { ROM_IPL,ROM_FONT8,-1 },{ ROM_IPL_TURBO,ROM_FONT8,ROM_FONT16 } };
void MCHSetROMs(ROMFILE *files) { roms = files; }
const char *MCHModelName(int n) { return names[n]; }
int MCHGetModel(void) { return nextModel; }
void MCHSetModel(int n) { if (n >= 0 && n < MCH_MODELS) nextModel = n; }
static const char *_Missing(int n) {
    for (int i = 0;i < 3;i++) if (needs[n][i] >= 0 && roms[needs[n][i]].data == NULL) return roms[needs[n][i]].name;
    return "";
}
bool MCHHasModel(int n) { return roms != NULL && _Missing(n)[0] == '\0'; }
const char *MCHMissingROMs(void) { return _Missing(nextModel); }

/**
 * @brief      The four kanji ROMs, with each character's halves together. NULL if they aren't all there.
 */
static const uint8_t *_JoinKanji(void) {
    static uint8_t *joined = NULL;
    static const uint8_t order[4] = { 3,1,2,0 };                                    // 4, 2, 3, 1
    if (joined != NULL) return joined;
    for (int i = 0;i < 4;i++) if (roms[ROM_KANJI1 + i].data == NULL) return NULL;
    joined = _Allocate(0x20000,false);
    for (int n = 0;n < 0x1000 && joined != NULL;n++) {
        for (int half = 0;half < 2;half++) memcpy(joined + n * 32 + half * 16,roms[ROM_KANJI1 + order[(n >> 11) * 2 + half]].data + (n & 0x7FF) * 16,16);
    }
    return joined;
}

void MCHSetMonitor(int isHigh) { isHighMonitor = isHigh; }
int MCHGetMonitor(void) { return isHighMonitor; }
void MCHSetFM(int on) { hasFM = on; }
int MCHGetFM(void) { return hasFM; }

void MCHPressReset(void) {
    isIPL = true;isTogether = false;
    portA = 0;portC = 0x40;screenMode = 0;fdc.isHigh = fdc.isSingle = false;planes = graphics;fdcControl = 0;
    priority = 0;palette[0] = 0xAA;palette[1] = 0xCC;palette[2] = 0xF0;
    _Map();_SetTimes();
    AUDReset();
    FDCReset(&fdc);
    SUBReset();TAPReset();KEYReset();
    Z80Reset();TRBReset();
}

void MCHPressNMI(void) { Z80NMI(); }

void MCHReset(void) {
    static const uint8_t usual[16] = { 55,40,45,0x34,31,2,25,28,0,7 };
    model = nextModel;isTurbo = model == X1_TURBO;
    const ROMFILE *f = &roms[isTurbo ? ROM_IPL_TURBO : ROM_IPL];
    for (int a = 0;a < 0x8000;a += f->size) memcpy(ipl + a,f->data,f->size);
    font8 = roms[ROM_FONT8].data;kanji = _JoinKanji();font16 = (roms[ROM_FONT16].data != NULL) ? roms[ROM_FONT16].data : nowhere;
    memset(ram,0,0x10000);memset(attributes,0,0x800);memset(characters,0,0x1000);memset(shapes,0,0x1800);memset(graphics,0,6 * PLANE);
    memset(textWritten,0,sizeof(textWritten));memset(graphicsWritten,0,sizeof(graphicsWritten));
    memset(crtc,0,sizeof(crtc));memcpy(crtc,usual,sizeof(usual));
    MCHPressReset();
    VIDRedraw();
}

void MCHSetTurbo(bool on) { turbo = on;turboRate = 1; }
bool MCHGetTurbo(void) { return turbo; }

/**
 * @brief      After a frame : change turbo's speed for what is left of the time.
 *
 * @param[in]  taken  Microseconds that the frame took
 * @param[in]  most   What it can take
 */
void MCHAdjustTurbo(int taken,int most) {
    if (!turbo || taken <= 0) return;
    int better = turboRate * most / taken;
    if (better > turboRate + 1) better = turboRate + 1;                             // Slowly up, but straight down.
    turboRate = (better < 1) ? 1 : (better > TURBO_MOST) ? TURBO_MOST : better;
}

// *******************************************************************************************
//
//                                    What a line has
//
// *******************************************************************************************

static const uint8_t twice[16] = { 0x00,0x03,0x0C,0x0F,0x30,0x33,0x3C,0x3F,0xC0,0xC3,0xCC,0xCF,0xF0,0xF3,0xFC,0xFF };

//
//      The turbo can show each line twice. An X1's program doesn't know of that, and the IPL leaves it on with a 400 line monitor. Then
//      its characters of 8 lines would have only their top halves, so with 8 it isn't done.
//
static inline bool _IsDoubled(void) { return isTurbo && (screenMode & 2) && raster > 8; }

/**
 * @brief      The three planes of the characters.
 *
 * @param      job   The line
 * @param[in]  row   Which characters
 * @param[in]  l     Which of their lines
 */
static void KEEPINRAM(_Text)(MCHLINE *job,int row,int l) {
    const int from = start + row * columns,shown = job->columns;
    const bool isTall = (attributes[from & 0x7FF] & 0x40) != 0;                     // Only if the first of the row is
    const bool isHigh = (screenMode & 1) && _IsDoubled(),is16 = isTurbo && (screenMode & 4);
    if (isHigh) l >>= 1;                                                            // (Each line is shown twice.)
    int has = 0;
    for (int x = 0;x < shown;x++) {
        const int at = (from + x) & 0x7FF,a = attributes[at],c = characters[at];
        const int k = isTurbo ? characters[0x800 + at] : 0;
        int y = l;
        uint8_t b,r,g;
        if (isTall && (a & 0x40) && !(k & 0x80)) {                                  // Twice as high : the lower half, if it is the one above again
            const int above = (at - columns) & 0x7FF;
            if (row > 0 && characters[above] == c && attributes[above] == a) y += (is16 && !(a & 0x20)) ? 16 : 8;
            y >>= 1;
        }
        if (k & 0x80) {
            const int n = (c | ((k & 0x1F) << 8)) * 32 + ((k & 0x40) ? 16 : 0) + y;
            b = r = g = (y < 16 && kanji != NULL) ? kanji[n & 0x1FFFF] : 0;
            if ((k & 0x20) && l == raster - 1) b = r = g = 0xFF;                    // Underlined
        } else if (a & 0x20) {
            has |= HAS_SHAPES;
            const uint8_t *s = shapes + c * 8 + y;
            if (y < 8) { b = s[0];r = s[0x800];g = s[0x1000]; } else b = r = g = 0;
        } else b = r = g = is16 ? ((y < 16) ? font16[c * 16 + y] : 0) : (y < 8) ? font8[c * 8 + y] : 0;
        if (!(a & 1)) b = 0;
        if (!(a & 2)) r = 0;
        if (!(a & 4)) g = 0;
        if (a & 0x10) has |= HAS_FLASHING;
        if ((a >> 3 & 1) ^ ((a >> 4) & (frame >> 4) & 1)) { b ^= 0xFF;r ^= 0xFF;g ^= 0xFF; } // The other way round, or flashing
        if (a & 0x80) {                                                             // Twice as wide : over the next one
            job->text[0][x] = twice[b >> 4];job->text[1][x] = twice[r >> 4];job->text[2][x] = twice[g >> 4];
            if (++x >= shown) break;
            b = twice[b & 15];r = twice[r & 15];g = twice[g & 15];
        }
        job->text[0][x] = b;job->text[1][x] = r;job->text[2][x] = g;
    }
    lineHas[job->line] = has;
}

/**
 * @return     false if nothing in a line has been written to since it was last drawn
 */
static bool KEEPINRAM(_IsNew)(int line,int row,int l) {
    const uint32_t when = lineDrawn[line];
    if (settingsWritten >= when || ((lineHas[line] & HAS_SHAPES) && shapesWritten >= when) || ((lineHas[line] & HAS_FLASHING) && flashed >= when)) return true;
    const int from = start + row * columns,bank = ((_IsDoubled() ? l >> 1 : l) & 7) * 0x800;
    for (int at = from & ~((1 << PART) - 1);at < from + columns;at += 1 << PART) {
        const int a = at & 0x7FF;
        if (textWritten[a >> PART] >= when || graphicsWritten[(bank + a) >> PART] >= when) return true;
    }
    if (row == 0) return false;                                                     // (Tall characters look at the row above.)
    for (int at = (from - columns) & ~((1 << PART) - 1);at < from;at += 1 << PART) if (textWritten[(at & 0x7FF) >> PART] >= when) return true;
    return false;
}

static void KEEPINRAM(_Draw)(bool all,bool isChanged) {
    static MCHLINE job;
    const int row = lineNow / raster,l = lineNow - row * raster;
    const bool isHigh = shownLines > 260;
    if (!isChanged && !_IsNew(lineNow,row,l)) { if (!isHigh) return; if (!_IsNew(lineNow ^ 1,(lineNow ^ 1) / raster,(lineNow ^ 1) % raster)) return; } // (Two are drawn together.)
    lineDrawn[lineNow] = drawn;job.isAll = all;
    job.line = lineNow;job.height = (shownLines > MCH_LINES) ? MCH_LINES : shownLines;
    job.isWide = (portC & 0x40) != 0;
    const int most = job.isWide ? MCH_COLUMNS / 2 : MCH_COLUMNS;
    job.columns = (columns > most) ? most : columns;job.isHigh = isHigh;
    job.priority = priority;memcpy(job.palette,palette,3);
    if (job.columns < MCH_COLUMNS) { memset(job.text,0,sizeof(job.text));memset(job.graphics,0,sizeof(job.graphics)); }
    _Text(&job,row,l);
    const uint8_t *shown = graphics + ((isTurbo && (screenMode & 8)) ? 3 * PLANE : 0);
    const int bank = (_IsDoubled() ? l >> 1 : l) & 7;
    int from = (start + row * columns) & 0x7FF;
    int first = 0x800 - from;                                                       // Before it goes round
    if (first > job.columns) first = job.columns;
    for (int p = 0;p < 3;p++) {
        const uint8_t *g = shown + p * PLANE + bank * 0x800;
        memcpy(job.graphics[p],g + from,first);
        if (first < job.columns) memcpy(job.graphics[p] + first,g,job.columns - first);
    }
    VIDLine(&job);
}

static void KEEPINRAM(_RunLine)(void) {
    linePart += lineParts;
    lineLength = linePart / LINE_PART;linePart %= LINE_PART;
    while ((int)base < lineLength) {
        int to = lineLength;
        const int64_t next = TRBNext() - lineStart;                                 // An interrupt, or the DMA
        if (next < to) to = (next > (int)base) ? next : (int)base + 1;
        const int ran = Z80Execute((to - (int)base) * rate);
        if (ran == 0) { base = lineLength;break; }                                  // (The debugger has it stopped, and it is being closed.)
        base += (rate == 1) ? ran : (ran + rate - 1) / rate;
        z80.elapsed = 0;
        TRBUpdate(lineStart + base);
    }
    base -= lineLength;
    lineStart += lineLength;
    AUDAdvance(lineStart);
}

void KEEPINRAM(MCHRunFrame)(bool draw) {
    #ifdef CPU_DEBUGGER
    DBGNewFrame();
    #endif
    const uint64_t before = z80.totalCycles;
    rate = turbo ? turboRate : 1;
    KEYUpdate();TAPUpdate();DSKUpdate();
    const bool isBlank = columns == 0 || shownLines < 2;
    static bool wasBlank = false;
    const bool all = draw && (VIDTakeRedraw() || isBlank != wasBlank);
    if (draw) { wasBlank = isBlank;drawn++; }
    const bool isChanged = all || settingsWritten + 1 >= drawn;                     // Its size or colours did, perhaps half way down the last one
    if (draw && isBlank) { static const MCHLINE none = { .height = 1 };VIDLine(&none); }
    for (lineNow = 0;lineNow < frameLines;lineNow++) {
        if (draw && !isBlank && lineNow < shownLines && lineNow < MCH_LINES) _Draw(all,isChanged);
        _RunLine();
        #ifdef CPU_DEBUGGER
        if (!COMAppRunning()) break;
        #endif
    }
    if (draw) VIDFrame();
    lineNow = 0;frame++;
    if ((frame & 15) == 0) flashed = drawn;
    MCHGetStatistics()->cycles += z80.totalCycles - before;
}
