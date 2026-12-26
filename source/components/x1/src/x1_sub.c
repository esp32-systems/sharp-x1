// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      x1_sub.c
//      Purpose :   The 80C49 : the keyboard, the tape's buttons and the clock
//      Date :      26th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      It has one port. A command is written there, then what it needs, or its answer is read. This does what each does, not its
//      program, which nobody has read out.
//
//          D0-D7   Set a timer, 6 bytes                E8      What E7 was
//          D8-DF   and read it                         E9 n    The tape : eject, stop, play, on, back, on and back to a gap, and 0A record
//          E3      Three bytes of keys, for games      EA      What it is doing
//          E4 n    The keyboard interrupts, with n     EB      Bit 0 it isn't at the end, 1 there is one, 2 it can be written
//          E6      The key : what is held with it,     EC      Set the date, 3 bytes       ED  and read it
//                  then its character                  EE      Set the time, 3 bytes       EF  and read it
//          E7 n    The television
//

#include <string.h>
#include <time.h>
#include "common_module.h"
#include "x1_module.h"

#define WAITS           (10)                                                        // Frames for an answer to be read

static uint8_t answer[8];
static int answers = 0,answerAt = 0;                                                // How many, and how many were read
static uint8_t command = 0,taken[8];                                                // One that wants more, and what it has
static int wanted = 0,has = 0;
static uint8_t vector = 0,television = 0;
static uint8_t timers[8][6];
static int64_t clockOffset = 0;                                                     // Seconds, from ours to its

void SUBReset(void) { answers = answerAt = wanted = has = 0;vector = 0; }
bool SUBHasData(void) { return answerAt < answers; }

uint8_t SUBRead(void) {
    if (answers == 0) return 0xFF;
    if (answerAt < answers) return answer[answerAt++];
    return answer[answers - 1];                                                     // (What was last there stays.)
}

static void _Answer(int count) { answers = count;answerAt = 0; }
static uint8_t _BCD(int n) { return (n / 10 % 10) << 4 | (n % 10); }
static int _Binary(uint8_t d) { return (d >> 4) * 10 + (d & 15); }

static struct tm _Time(void) {
    time_t t = time(NULL) + clockOffset;
    struct tm m;
    #ifdef _WIN32
    m = *localtime(&t);
    #else
    localtime_r(&t,&m);
    #endif
    if (m.tm_year < 80) { m.tm_year = 86;m.tm_mon = 0;m.tm_mday = 1;m.tm_wday = 3; } // (The board doesn't know.)
    return m;
}

static void _SetTime(struct tm m) { m.tm_isdst = -1;const time_t t = mktime(&m);if (t != (time_t)-1) clockOffset = t - time(NULL); }

/**
 * @brief      A command that has all that it wants.
 */
static void _Do(uint8_t c) {
    struct tm m = _Time();
    switch(c) {
        case 0xE3:  for (int i = 0;i < 3;i++) answer[i] = KEYGame(i);
                    _Answer(3);break;
        case 0xE4:  vector = taken[0];break;
        case 0xE6:  answer[0] = KEYShifts();answer[1] = KEYCode();_Answer(2);break;
        case 0xE7:  television = taken[0];break;
        case 0xE8:  answer[0] = television;_Answer(1);break;
        case 0xE9:  TAPCommand(taken[0],MCHNow());break;
        case 0xEA:  answer[0] = TAPStatus();_Answer(1);break;
        case 0xEB:  answer[0] = 0x04 | (TAPIsIn() ? 0x02 : 0) | (TAPAtEnd() ? 0 : 0x01);_Answer(1);break;
        case 0xEC:  m.tm_mday = _Binary(taken[0]);m.tm_mon = (taken[1] >> 4) - 1;m.tm_year = _Binary(taken[2]) + (_Binary(taken[2]) < 70 ? 100 : 0);
                    _SetTime(m);break;
        case 0xED:  answer[0] = _BCD(m.tm_mday);answer[1] = (m.tm_mon + 1) << 4 | m.tm_wday;answer[2] = _BCD(m.tm_year % 100);_Answer(3);break;
        case 0xEE:  m.tm_hour = _Binary(taken[0]);m.tm_min = _Binary(taken[1]);m.tm_sec = _Binary(taken[2]);_SetTime(m);break;
        case 0xEF:  answer[0] = _BCD(m.tm_hour);answer[1] = _BCD(m.tm_min);answer[2] = _BCD(m.tm_sec);_Answer(3);break;
        default:
            if ((c & 0xF8) == 0xD0) memcpy(timers[c & 7],taken,6);
            if ((c & 0xF8) == 0xD8) { memcpy(answer,timers[c & 7],6);_Answer(6); }
    }
}

void SUBWrite(uint8_t data) {
    if (wanted > 0) {
        taken[has++] = data;
        if (has == wanted) { wanted = 0;_Do(command); }
        return;
    }
    command = data;has = 0;answers = answerAt = 0;
    wanted = ((data & 0xF8) == 0xD0) ? 6 : (data == 0xE4 || data == 0xE7 || data == 0xE9) ? 1 : (data == 0xEC || data == 0xEE) ? 3 : 0;
    if (wanted == 0) _Do(data);
}

/**
 * @brief      A key has gone down or up, or repeats. Its interrupt comes with E6's answer.
 *
 * @return     false if it can't be told now
 */
bool SUBKeyboard(void) {
    static int waited = 0;
    if (vector == 0) return true;
    if (wanted > 0 || (SUBHasData() && ++waited < WAITS)) return false;             // It is in the middle of something
    waited = 0;
    _Do(0xE6);
    MCHKeyInterrupt(vector);
    return true;
}

bool SUBWantsKeys(void) { return vector != 0; }
