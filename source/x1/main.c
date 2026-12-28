// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      main.c
//      Purpose :   Sharp X1 emulator, and X1 turbo
//      Date :      26th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Options, on the PC :
//
//          -start <file>       A disk or tape on the storage, that it starts from
//          -load <file>        The same, but from the PC
//          -disk0 <file>       A disk on the storage, in a drive. -disk1 to -disk3 are the others
//          -pcdisk1 <file>     One from the PC, in drive 1. What is written to it isn't kept
//          -tape <file>        A tape on the storage
//          -model <name>       x1 or turbo
//          -keypad             The cursor keys, and a gamepad, are the keypad
//          -slow               Tapes take as long as real ones
//          -turbo              The Z80 as fast as it will go
//          -speed <n>          Run at n times the speed, 1-16 ; 0 is flat out
//          -frames <n>         Run for n frames, then close
//          -screenshot <file>  Save the display (a PPM file on the PC) when it closes
//          -dump <file>        Save the RAM when it closes
//          -samples <file>     Save the sound : 16 bits, two channels, 48000Hz
//          -debug              Start stopped, in the debugger (Scroll Lock)
//          -type <text>        Type this once it has started. \n is RETURN
//

#include "x1.h"
#include "x1_module.h"
#include "control_module.h"
#include "network_module.h"
#include "input.h"
#include "menu.h"
#ifdef CPU_DEBUGGER
#include "z80_debugger.h"
#endif
#include <string.h>
#include <strings.h>
#include <stdlib.h>

#define FLAT_OUT_US     (14000)
#define REPORT_FRAMES   (500)
#define MOST_LOADED     (4 * 1024 * 1024)

static ROMFILE roms[MCH_ROMS + 1] = {                                               // In MCHROM's order. Only the ones for the model have to be there
    { "ipl.x1",0x1000,true },{ "ipl.x1t",0x8000,true },{ "font8.x1",0x800,true },{ "font16.x1",0x1000,true },{ "kanji1.x1",0x8000,true },
    { "kanji2.x1",0x8000,true },{ "kanji3.x1",0x8000,true },{ "kanji4.x1",0x8000,true },{ NULL }
};

static int speed = -1;
static bool isModelAsked = false;                                                   // With -model
static FILE *samples = NULL;                                                        // -samples
static uint32_t framesWanted = 0;
static const char *pictureFile = NULL,*dumpFile = NULL;
static const char *typeText = NULL,*secondFile = NULL,*loadFile = NULL,*startFile = NULL;

static void _Options(void) {
    for (int i = 0;i < COMArgumentCount();i++) {
        const char *option = COMArgument(i),*value = COMArgument(i + 1);
        #ifdef CPU_DEBUGGER
        if (strcmp(option,"-debug") == 0) DBGStartStopped();
        #endif
        if (strcmp(option,"-turbo") == 0) MCHSetTurbo(true);
        if (strcmp(option,"-nofm") == 0) MCHSetFM(false);
        if (strcmp(option,"-200") == 0) MCHSetMonitor(false);
        if (strcmp(option,"-keypad") == 0) KEYSetCursors(true);
        if (strcmp(option,"-slow") == 0) TAPSetFast(false);
        if (value == NULL) continue;
        if (strcmp(option,"-model") == 0) {
            static const char *names[MCH_MODELS] = { "x1","turbo" };
            for (int m = 0;m < MCH_MODELS;m++) if (strcasecmp(value,names[m]) == 0) { MCHSetModel(m);isModelAsked = true; }
            if (!isModelAsked) LOG("There is no model %s",value);
        }
        if (strcmp(option,"-speed") == 0) speed = atoi(value);
        if (strcmp(option,"-frames") == 0) framesWanted = atoi(value);
        if (strcmp(option,"-screenshot") == 0) pictureFile = value;
        if (strcmp(option,"-dump") == 0) dumpFile = value;
        if (strcmp(option,"-type") == 0) typeText = value;
        if (strcmp(option,"-load") == 0) loadFile = value;
        if (strcmp(option,"-pcdisk1") == 0) secondFile = value;
        if (strcmp(option,"-start") == 0) startFile = value;
        if (strncmp(option,"-disk",5) == 0 && option[5] >= '0' && option[5] < '0' + MCH_DRIVES && !DSKInsert(option[5] - '0',value)) LOG("%s can't be used as a disk",value);
        if (strcmp(option,"-tape") == 0 && !TAPInsert(value)) LOG("%s can't be used as a tape",value);
        if (strcmp(option,"-samples") == 0) samples = fopen(value,"wb");
    }
}

/**
 * @brief      -load : a disk or tape, from the PC.
 */
static bool _Load(const char *loadFile,int drive) {
    FILE *f = fopen(loadFile,"rb");
    uint8_t *data = (f == NULL) ? NULL : malloc(MOST_LOADED);
    const int size = (data == NULL) ? 0 : (int)fread(data,1,MOST_LOADED,f);
    if (f != NULL) fclose(f);
    if (size == 0) { free(data);LOG("%s can't be loaded",loadFile);return false; }
    const char *name = strrchr(loadFile,'/');
    char where[FS_MAXFILENAMESIZE+1];
    snprintf(where,sizeof(where),"/%s",(name == NULL) ? loadFile : name + 1);
    const bool ok = INPIsTape(where) ? TAPInsertData(where,data,size) : DSKInsertData(drive,where,data,size);
    free(data);
    return ok;
}

static bool _SavePicture(void) {
    FILE *f = fopen(pictureFile,"wb");
    if (f == NULL) { LOG("Can't write %s",pictureFile);return false; }
    VIDRedraw();MCHRunFrame(true);
    fprintf(f,"P6\n%d %d\n255\n",DSP_WIDTH,DSP_HEIGHT);
    const uint8_t *p = DSPGetFrameBuffer();
    for (int i = 0;i < DSP_WIDTH * DSP_HEIGHT;i++,p += 3) { fputc(p[2],f);fputc(p[1],f);fputc(p[0],f); }
    return fclose(f) == 0;
}

static bool _SaveMemory(void) {
    FILE *f = fopen(dumpFile,"wb");
    if (f == NULL) { LOG("Can't write %s",dumpFile);return false; }
    for (int a = 0;a < 0x10000;a++) fputc(MCHPeek(a),f);
    for (int a = 0x2000;a < 0x10000;a++) fputc(MCHVideo(a),f);
    return fclose(f) == 0;
}

/**
 * @brief      Only the ROMs of the model that is chosen have to be there. Without them, be another, unless this one was asked for. If
 *             there are none, wait for them.
 */
static bool _CheckROMs(void) {
    if (MCHMissingROMs()[0] == '\0') return true;
    for (int i = 0;i < MCH_MODELS && !isModelAsked;i++) if (MCHHasModel(i)) { MCHSetModel(i);return true; }
    roms[ROM_IPL].isOptional = roms[ROM_FONT8].isOptional = false;
    CTLSetWaiting(true);
    if (!ROMLoad("sharp-x1",roms,CTLUpdate)) return false;
    CTLSetWaiting(false);
    return true;
}

/**
 * @brief      -samples : a frame's.
 */
static void _SaveSamples(void) {
    static int16_t buffer[2 * 1000];
    static uint32_t part = 0;
    part += (uint32_t)SNDGetSampleFrequency() * (mchFrameTime / 8);
    const int count = part / 125000;
    part %= 125000;
    AUDFill(buffer,count);
    fwrite(buffer,4,count,samples);
}

int MAINPROGRAM(void) {
    STGInitialise();
    DSPInitialise();
    HIDInitialise();
    SNDInitialise();
    NETInitialise();
    if (!MCHInitialise()) { LOG("Not enough memory");return 1; }
    if (!ROMLoad("sharp-x1",roms,CTLUpdate)) return 1;
    MCHSetROMs(roms);
    AUDInitialise(SNDGetSampleFrequency());
    INPInitialise();
    #ifdef CPU_DEBUGGER
    DBGSetIdle(CTLUpdate);
    #endif
    SETSetVolume(SETGetVolume());
    SETLoad();
    _Options();
    if (samples == NULL) SNDSetSource(AUDFill);
    if (!_CheckROMs()) return 1;
    if (loadFile != NULL && !_Load(loadFile,0)) return 1;
    if (secondFile != NULL && !_Load(secondFile,1)) return 1;
    if (startFile == NULL || !INPStart(startFile)) INPRestart();
    if (startFile != NULL && TAPWhere()[0] == '\0' && DSKWhere(0)[0] == '\0') LOG("%s can't be started",startFile);
    if (typeText != NULL) INPTypeWhenReady(typeText);
    if (speed >= 0) MCHSetSpeed(speed);
    LOG("X1 started");
    MCHSTATISTICS *s = MCHGetStatistics(),last = *s;
    while (COMAppRunning()) {
        const uint64_t from = COMClockMicroseconds();
        bool enough = false;
        CTLUpdate();
        if (MENUpdate()) { COMUpdate();continue; }
        INPUpdate();
        while (MCHUpdate()) {
            INPFrame();
            if (samples != NULL) _SaveSamples();
            enough = framesWanted != 0 && s->frames >= framesWanted;
            if (s->frames % REPORT_FRAMES == 0 && framesWanted == 0) {
                LOG("%d%% busy, %d of %d drawn, %dus out of step",
                    (int)((s->busy - last.busy) * 100 / ((uint64_t)REPORT_FRAMES * mchFrameTime)),
                    (int)(s->drawn - last.drawn),REPORT_FRAMES,s->outOfStep);
                last = *s;
            }
            if (enough || MCHGetSpeed() != 0 || COMClockMicroseconds() - from >= FLAT_OUT_US) break;
        }
        if (enough) break;
        COMUpdate();
    }
    TAPSave();DSKSave();
    if (samples != NULL) fclose(samples);
    if (pictureFile != NULL && !_SavePicture()) return 1;
    if (dumpFile != NULL && !_SaveMemory()) return 1;
    return 0;
}
