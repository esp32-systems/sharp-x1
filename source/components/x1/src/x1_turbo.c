// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      x1_turbo.c
//      Purpose :   The interrupts, the counters, and the turbo's DMA, kanji and serial ports
//      Date :      26th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      The Z80's own parts are in a chain : one has to wait while one before it is being dealt with, until RETI. The keyboard's is
//      the last, and isn't told of RETI.
//
//      A Z80 CTC is four counters, each of 1 to 256. A timer counts the Z80's clock divided by 16 or 256. The last
//      can count how often the first has got to zero, and the turbo's middle two can count 2MHz. There is one in the turbo, and one on the FM board.
//
//      The Z80 DMA moves bytes between memory and ports. It has the Z80's time while it does, and waits while the disk isn't ready.
//

#include <string.h>
#include "common_module.h"
#include "x1_module.h"
#include "x1_local.h"

#define NEVER           (INT64_MAX)
#define CHANNELS        (4)

// *******************************************************************************************
//
//                                         Interrupts
//
// *******************************************************************************************

static uint32_t pending = 0,serving = 0;                                            // A bit for each INT_xxx, the first is the most important
static uint8_t vectors[INT_COUNT];

static void KEEPINRAM(_SetLine)(void) {
    const uint32_t first = pending & -pending;
    Z80SetIRQ(first != 0 && (serving == 0 || first < (serving & -serving)));
}

void KEEPINRAM(INTRequest)(int which,int vector) { vectors[which] = vector;pending |= 1u << which;_SetLine(); }
static void _Forget(int which) { pending &= ~(1u << which);_SetLine(); }

uint8_t KEEPINRAM(INTAcknowledge)(void) {
    if (pending == 0) return 0xFF;
    const int n = __builtin_ctz(pending);
    pending &= ~(1u << n);
    if (n != INT_KEY) serving |= 1u << n;
    _SetLine();
    return vectors[n];
}

void KEEPINRAM(INTReturn)(void) { serving &= serving - 1;_SetLine(); }

// *******************************************************************************************
//
//                                          The CTCs
//
// *******************************************************************************************

typedef struct {
    uint8_t control;
    bool isRunning,constantNext;
    int constant;                                                                   // 1 to 256
    int unit;                                                                       // T-states for each that is counted. 0 : there are none
    int64_t next;                                                                   // When it is zero
} CHANNEL;

static struct { CHANNEL channel[CHANNELS];uint8_t vector; } ctcs[CTCS];

static int _Unit(int n,int c) {
    const CHANNEL *p = &ctcs[n].channel[c],*first = &ctcs[n].channel[0];
    if (!(p->control & 0x40)) return (p->control & 0x20) ? 256 : 16;
    if (c == 3) return (first->isRunning && first->unit != 0) ? first->unit * first->constant : 0;
    return (n == CTC_TURBO && c != 0) ? 2 : 0;                                      // 2MHz, or nothing
}

static int KEEPINRAM(_Left)(const CHANNEL *p,int64_t now) {
    if (!p->isRunning || p->unit == 0) return p->constant;
    const int64_t left = (p->next - now + p->unit - 1) / p->unit;
    return (left < 1) ? 1 : left;
}

uint8_t KEEPINRAM(CTCRead)(int n,int c,int64_t now) {
    TRBRun(now);
    return _Left(&ctcs[n].channel[c],now);
}

/**
 * @brief      The first has started, so the last, if it counts that, does.
 */
static void _Again(int n,int64_t now) {
    CHANNEL *p = &ctcs[n].channel[3];
    if (!(p->control & 0x40)) return;
    p->unit = _Unit(n,3);
    p->next = (p->unit == 0) ? NEVER : now + (int64_t)p->constant * p->unit;
}

void CTCWrite(int n,int c,uint8_t data,int64_t now) {
    CHANNEL *p = &ctcs[n].channel[c];
    TRBRun(now);
    z80.stop = true;                                                                // (When it next has to stop is different.)
    if (p->constantNext) {
        p->constantNext = false;p->constant = (data == 0) ? 256 : data;
        if (p->isRunning) return;                                                   // From when it is next zero
        p->isRunning = true;p->unit = _Unit(n,c);
        p->next = (p->unit == 0) ? NEVER : now + (int64_t)p->constant * p->unit;
        if (c == 0 && ctcs[n].channel[3].isRunning) _Again(n,now);
        return;
    }
    if (!(data & 1)) { if (c == 0) ctcs[n].vector = data & 0xF8; return; }
    const int left = _Left(p,now);
    p->control = data;p->constantNext = (data & 4) != 0;
    if (data & 2) p->isRunning = false;
    p->unit = _Unit(n,c);
    if (p->isRunning) p->next = (p->unit == 0) ? NEVER : now + (int64_t)left * p->unit;
    if (!(data & 0x80)) _Forget(INT_CTC + n * CHANNELS + c);
}

static void KEEPINRAM(_RunCTC)(int n,int64_t now) {
    for (int c = 0;c < CHANNELS;c++) {
        CHANNEL *p = &ctcs[n].channel[c];
        if (!p->isRunning || now < p->next) continue;
        const int64_t period = (int64_t)p->constant * p->unit;
        p->next += ((now - p->next) / period + 1) * period;
        if (p->control & 0x80) INTRequest(INT_CTC + n * CHANNELS + c,ctcs[n].vector | (c << 1));
    }
}

// *******************************************************************************************
//
//                                          The DMA
//
// *******************************************************************************************

typedef struct { bool isPort;int step;uint16_t start,address; } SIDE;               // step : what is added to it each time

static struct {
    SIDE side[2];                                                                   // A and B
    uint16_t length;                                                                // One less than how many. 0 is 64K,
    uint32_t count;                                                                 // and how many are done
    uint8_t mode,matchByte,mask,control,vector;
    bool isAToB,isReadyHigh,isAuto,isEnabled,isForced,isInterrupting,isAtEnd,isMatched;
    uint8_t *follow[6];                                                             // Where what is written next goes
    int follows,followed;
    uint8_t readMask,answer[7];
    int answers,answerAt;
} dma;

static void _Follow(uint8_t *to) { dma.follow[dma.follows++] = to; }

static void _Load(void) {
    dma.side[0].address = dma.side[0].start;dma.side[1].address = dma.side[1].start;
    dma.count = 0;dma.isAtEnd = dma.isMatched = false;
}

static void _MakeAnswer(void) {
    const uint8_t status = 0xC0 | (dma.isAtEnd ? 0 : 0x20) | (dma.isMatched ? 0 : 0x10) | 0x08 | (DSKRequest() ? 0 : 0x02) | (dma.count != 0 ? 0x01 : 0);
    const uint8_t all[7] = { status,dma.count,dma.count >> 8,dma.side[0].address,dma.side[0].address >> 8,dma.side[1].address,dma.side[1].address >> 8 };
    dma.answers = dma.answerAt = 0;
    for (int i = 0;i < 7;i++) if (dma.readMask & (1 << i)) dma.answer[dma.answers++] = all[i];
}

uint8_t DMARead(void) {
    if (dma.answers == 0) return 0xFF;
    const uint8_t d = dma.answer[dma.answerAt++];
    if (dma.answerAt >= dma.answers) dma.answerAt = 0;
    return d;
}

static void _Command(uint8_t d) {
    switch(d) {
        case 0xC3:  dma.isEnabled = dma.isForced = dma.isInterrupting = dma.isAuto = false;dma.follows = 0;_Forget(INT_DMA);break;
        case 0xCF:  _Load();dma.isForced = false;break;
        case 0xD3:  dma.count = 0;dma.isAtEnd = dma.isMatched = false;break;        // Go on from where it is
        case 0xAF:  dma.isInterrupting = false;break;
        case 0xAB:  dma.isInterrupting = true;break;
        case 0xA3:  dma.isInterrupting = dma.isForced = false;_Forget(INT_DMA);break;
        case 0xBF:  { const uint8_t was = dma.readMask;dma.readMask = 1;_MakeAnswer();dma.readMask = was; }
                    break;
        case 0x8B:  dma.isAtEnd = dma.isMatched = false;break;
        case 0xA7:  _MakeAnswer();break;
        case 0xB3:  dma.isForced = true;break;
        case 0x87:  dma.isEnabled = true;break;
        case 0x83:  dma.isEnabled = false;break;
        case 0xBB:  _Follow(&dma.readMask);break;
    }
}

void DMAWrite(uint8_t d) {
    z80.stop = true;
    if (dma.followed < dma.follows) {
        uint8_t *to = dma.follow[dma.followed++];
        *to = d;
        if (dma.followed == dma.follows) dma.followed = dma.follows = 0;
        if (to == &dma.control) {                                                   // What interrupts, and there can be more after it
            if (d & 8) { static uint8_t pulse;_Follow(&pulse); }
            if (d & 16) _Follow(&dma.vector);
        }
        return;
    }
    static uint8_t timing;
    dma.follows = dma.followed = 0;
    if (!(d & 0x80)) {
        if (d & 3) {                                                                // WR0 : what it does, and A
            dma.isAToB = (d & 4) != 0;dma.mode = d & 3;
            uint8_t *a = (uint8_t *)&dma.side[0].start,*l = (uint8_t *)&dma.length; // (Both computers are little endian.)
            if (d & 0x08) _Follow(a);
            if (d & 0x10) _Follow(a + 1);
            if (d & 0x20) _Follow(l);
            if (d & 0x40) _Follow(l + 1);
        } else {                                                                    // WR1 : A's kind, WR2 : B's
            SIDE *s = &dma.side[(d & 4) ? 0 : 1];
            s->isPort = (d & 8) != 0;
            s->step = (d & 0x20) ? 0 : (d & 0x10) ? 1 : -1;
            if (d & 0x40) _Follow(&timing);
        }
        return;
    }
    switch(d & 3) {
        case 0:                                                                     // WR3 : searching
            if (d & 0x08) _Follow(&dma.mask);
            if (d & 0x10) _Follow(&dma.matchByte);
            dma.isInterrupting = (d & 0x20) != 0;
            if (d & 0x40) dma.isEnabled = true;
            break;
        case 1: {                                                                   // WR4 : B, and its interrupts
            uint8_t *b = (uint8_t *)&dma.side[1].start;
            if (d & 0x04) _Follow(b);
            if (d & 0x08) _Follow(b + 1);
            if (d & 0x10) _Follow(&dma.control);
            break;
        }
        case 2:                                                                     // WR5
            if (d & 0x40) break;
            dma.isReadyHigh = (d & 0x08) != 0;dma.isAuto = (d & 0x20) != 0;
            break;
        case 3: _Command(d);break;
    }
}

static inline bool _IsReady(void) { return dma.isForced || (DSKRequest() != dma.isReadyHigh); } // (The disk's is low when it is ready.)

/**
 * @brief      Move what can be. It is what is left of the line that is used, and more.
 */
static void KEEPINRAM(_RunDMA)(void) {
    while (dma.isEnabled && _IsReady()) {
        SIDE *from = &dma.side[dma.isAToB ? 0 : 1],*to = &dma.side[dma.isAToB ? 1 : 0];
        const uint8_t d = from->isPort ? MCHIn(from->address) : MCHPeek(from->address);
        if (dma.mode & 1) { if (to->isPort) MCHOut(to->address,d); else MCHPoke(to->address,d); }
        from->address += from->step;to->address += to->step;
        MCHTakeTime(7);                                                             // T-states : 3 for memory, 4 for a port
        const bool isMatch = (dma.mode & 2) && ((d ^ dma.matchByte) & ~dma.mask) == 0;
        if (isMatch) {
            dma.isMatched = true;
            if (dma.isInterrupting && (dma.control & 1)) INTRequest(INT_DMA,(dma.control & 0x20) ? (dma.vector & 0xF9) | 2 : dma.vector);
        }
        if (dma.count++ == ((dma.length == 0) ? 0x10000 : dma.length)) {
            dma.isAtEnd = true;
            if (dma.isInterrupting && (dma.control & 2)) INTRequest(INT_DMA,(dma.control & 0x20) ? (dma.vector & 0xF9) | 4 : dma.vector);
            if (dma.isAuto) { _Load();continue; }
            dma.isEnabled = false;
        }
    }
}

// *******************************************************************************************
//
//                                      Kanji, and the SIO
//
// *******************************************************************************************

//
//      0E80 and 0E81 are an address, 16 for each character : 0100 is JIS 2120, 60 characters to a row, and 4000 is 3020. A 1 to 0E82, after a 0,
//      takes it, if there is a new one : Gaiflame does that before each line. Then 0E80 is its left half and 0E81 its right, which goes on
//      to the next line.
//
//      In the ROMs each row is in three parts, with parts of others between them.
//
static uint16_t kanjiLatch = 0,kanjiAddress = 0;
static uint8_t kanjiControl = 0;
static bool isNewKanji = false;

static uint8_t _ReadKanji(int isRight) {
    const uint8_t *rom = MCHKanji();
    if (rom == NULL) return 0;
    const int n = kanjiAddress >> 4;
    if (n < 0x10) return 0;
    const int row = (n < 0x400) ? 0x21 + (n - 0x10) / 0x60 : 0x30 + (n - 0x400) / 0x60,column = ((n < 0x400) ? n - 0x10 : n - 0x400) % 0x60;
    static const uint8_t parts[3] = { 0,2,1 };
    const int code = (row < 0x30) ? (row - 0x20) * 0x20 + parts[column >> 5] * 0x100 : ((row < 0x40) ? 0x400 + (row - 0x30) * 0x20 : 0xA00 + (row - 0x40) * 0x20) + (column >> 5) * 0x200;
    return rom[((code + (column & 31)) * 32 + isRight * 16 + (kanjiAddress & 15)) & 0x1FFFF];
}

uint8_t KANRead(int reg) {
    const uint8_t d = _ReadKanji(reg & 1);
    if (reg == 1) kanjiAddress = (kanjiAddress & 0xFFF0) | ((kanjiAddress + 1) & 15);
    return d;
}

void KANWrite(int reg,uint8_t data) {
    if (reg == 0) kanjiLatch = (kanjiLatch & 0xFF00) | data;
    if (reg == 1) kanjiLatch = (kanjiLatch & 0xFF) | (data << 8);
    if (reg < 2) isNewKanji = true;
    if (reg == 2) {
        if (!(kanjiControl & 1) && (data & 1) && isNewKanji) { kanjiAddress = kanjiLatch;isNewKanji = false; }
        kanjiControl = data;
    }
}

//
//      The SIO has nothing plugged in. It is always ready to send.
//
static uint8_t sioRegister[2],sioVector = 0;
uint8_t SIORead(int reg) {
    const int channel = reg >> 1,r = sioRegister[channel];
    if (!(reg & 1)) return 0;
    sioRegister[channel] = 0;
    return (r == 0) ? 0x04 : (r == 1) ? 0x01 : (r == 2 && channel == 1) ? sioVector : 0;
}
void SIOWrite(int reg,uint8_t data) {
    const int channel = reg >> 1;
    if (!(reg & 1)) return;
    if (sioRegister[channel] == 2 && channel == 1) sioVector = data;
    sioRegister[channel] = (sioRegister[channel] == 0) ? data & 7 : 0;
}

// *******************************************************************************************
//
//                                            All of it
//
// *******************************************************************************************

void TRBReset(void) {
    pending = serving = 0;
    memset(ctcs,0,sizeof(ctcs));memset(&dma,0,sizeof(dma));memset(sioRegister,0,sizeof(sioRegister));
    dma.readMask = 0x7F;
    for (int n = 0;n < CTCS;n++) for (int c = 0;c < CHANNELS;c++) { ctcs[n].channel[c].constant = 256;ctcs[n].channel[c].unit = 16; }
    kanjiLatch = kanjiAddress = 0;kanjiControl = 0;
    _SetLine();
}

void KEEPINRAM(TRBRun)(int64_t now) {
    for (int n = 0;n < CTCS;n++) _RunCTC(n,now);
}

/**
 * @brief      Between instructions : what the time has come for.
 */
void KEEPINRAM(TRBUpdate)(int64_t now) {
    TRBRun(now);
    if (dma.isEnabled) _RunDMA();
}

/**
 * @return     When there will next be something, that the Z80 has to stop for
 */
int64_t KEEPINRAM(TRBNext)(void) {
    int64_t next = NEVER;
    for (int n = 0;n < CTCS;n++) {
        for (int c = 0;c < CHANNELS;c++) {
            const CHANNEL *p = &ctcs[n].channel[c];
            if (p->isRunning && (p->control & 0x80) && p->next < next) next = p->next;
        }
    }
    if (dma.isEnabled) { const int64_t disk = DSKNext();if (disk < next) next = disk; }
    return next;
}
