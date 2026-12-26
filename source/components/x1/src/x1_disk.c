// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      x1_disk.c
//      Purpose :   Disks : .d88 and .2d
//      Date :      26th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Disks are double density : 40 tracks of two sides, usually with 16 sectors of 256 bytes. The turbo has high density too, 77
//      tracks with 26. The files :
//
//          2D      Only the sectors : each track's side 0, then its side 1
//          D88     A header : 00 name, 1A 10 if it can't be written, 1B 00 (20 is a high density disk), 1C its size, 20 where each
//                  track is. A track is its sectors, and each has a header : track, side, number and size as its ID has them, how
//                  many there are (2), 40 for single density, 10 for deleted, its fault (B0 is a bad CRC), and at 0E its size (2)
//
//      What is written goes to its place in the file. If a track has been formatted, all of a .d88 is made again.
//      (_MakeTrack is from sam-coupe's sam_disk.c.)
//

#include <stdlib.h>
#include <string.h>
#include "common_module.h"
#include "storage_module.h"
#include "x1_module.h"
#ifndef RUNTIME
#include "esp_heap_caps.h"
#endif

#define TRACK_SIZE      (6250)                                                      // The usual, and the most
#define TRACK_SIZE_HIGH (10416)
#define MOST_TRACK      (40000)                                                     // (Some protected ones have sectors over others.)
#define MOST_SECTORS    (64)
#define MOST_DATA       (2 * 1024 * 1024)
#define HEADER          (0x2B0)
#define SECTOR_HEADER   (16)
#define TRACKS_2D       (80)                                                        // Both sides'
#define SIZE_2D         (0x1000)                                                    // Of each
#define SAVE_FRAMES     (50)                                                        // After it is quiet

typedef struct { uint8_t id[4];uint8_t *data;int size;bool isBad,isDeleted; } SECTOR;

static char where[MCH_DRIVES][FS_MAXFILENAMESIZE+1];
static uint8_t *file[MCH_DRIVES];                                                   // What is in it, as a .d88
static int fileSize[MCH_DRIVES];
static bool is2D[MCH_DRIVES],isFromPC[MCH_DRIVES];
static SECTOR sectors[MOST_SECTORS];

const char *DSKWhere(int drive) { return where[drive]; }
bool DSKIsBusy(void) { return FDCIsBusy(MCHDisks()); }

static void *_Allocate(int size) {
    #ifdef RUNTIME
    return calloc(1,size);
    #else
    return heap_caps_calloc(1,size,MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    #endif
}

static inline uint32_t _Long(const uint8_t *p) { return p[0] | (p[1] << 8) | (p[2] << 16) | ((uint32_t)p[3] << 24); }
static inline void _PutLong(uint8_t *p,uint32_t n) { for (int i = 0;i < 4;i++) p[i] = n >> (i * 8); }

// *******************************************************************************************
//
//                                          Tracks
//
// *******************************************************************************************

static uint8_t *_Fill(uint8_t *p,uint8_t d,int count) { memset(p,d,count);return p + count; }

static uint16_t _CRC(const uint8_t *from,const uint8_t *end) {
    uint16_t crc = 0xFFFF;
    for (;from < end;from++) {
        crc ^= *from << 8;
        for (int i = 0;i < 8;i++) crc = (crc & 0x8000) ? (crc << 1) ^ 0x1021 : crc << 1;
    }
    return crc;
}

static uint8_t *_EndBlock(const uint8_t *from,uint8_t *p,bool isBad) {              // Its CRC, from its mark
    const uint16_t crc = _CRC(from,p) ^ (isBad ? 0x5555 : 0);
    *p++ = crc >> 8;*p++ = crc;
    return p;
}

static int _Needs(const SECTOR *s,int count) {                                      // With the smallest gaps
    int used = 32;
    for (int i = 0;i < count;i++) used += 12 + 10 + 22 + 12 + 4 + s[i].size + 2 + 4;                   // (66)
    return used;
}

/**
 * @brief      Make a track, with the gaps that fit.
 */
static void _MakeTrack(uint8_t *to,int size,const SECTOR *s,int count) {
    int gap = (count == 0) ? 0 : (size - _Needs(s,count)) / count + 4;
    if (gap > 54) gap = 54;
    uint8_t *p = _Fill(to,0x4E,32),*from,*end = to + size;
    for (int i = 0;i < count;i++,s++) {
        if (p + 62 + s->size + gap > end) break;
        p = _Fill(p,0,12);from = p;p = _Fill(p,0xA1,3);
        *p++ = 0xFE;memcpy(p,s->id,4);
        p = _EndBlock(from,p + 4,false);
        p = _Fill(p,0x4E,22);p = _Fill(p,0,12);from = p;p = _Fill(p,0xA1,3);
        *p++ = s->isDeleted ? 0xF8 : 0xFB;memcpy(p,s->data,s->size);
        p = _EndBlock(from,p + s->size,s->isBad);
        p = _Fill(p,0x4E,gap);
    }
    _Fill(p,0x4E,end - p);
}

/**
 * @brief      Find the sectors that a track has.
 */
static int _TakeTrack(uint8_t *b,int size) {
    int count = 0;
    bool hasID = false;
    for (int i = 0;i + 10 < size && count < MOST_SECTORS;i++) {
        if (b[i] != 0xA1 || b[i + 1] != 0xA1 || b[i + 2] != 0xA1) continue;
        SECTOR *s = &sectors[count];
        if (b[i + 3] == 0xFE) { memcpy(s->id,b + i + 4,4);s->size = 128 << (b[i + 7] & 7);hasID = true;i += 9; }
        else if ((b[i + 3] == 0xFB || b[i + 3] == 0xF8) && hasID && i + 6 + s->size <= size) {
            s->data = b + i + 4;s->isDeleted = b[i + 3] == 0xF8;
            const uint8_t *end = s->data + s->size;
            s->isBad = _CRC(b + i,end) != ((end[0] << 8) | end[1]);
            i += 5 + s->size;hasID = false;count++;
        }
    }
    return count;
}

// *******************************************************************************************
//
//                                         The files
//
// *******************************************************************************************

/**
 * @brief      The sectors that a .d88 has for a track.
 *
 * @param[in]  isAll  Even any of single density, which aren't used
 */
static int _Sectors(uint8_t *d,int size,int track,bool isAll) {
    const uint32_t at = _Long(d + 0x20 + track * 4);
    const uint32_t first = _Long(d + 0x20);
    if (at == 0 || (first != 0 && first < 0x2B0 && track >= 160)) return 0;         // (An old one has less of a table.)
    uint8_t *p = d + at,*end = d + size;
    int count = 0,used = 32;
    for (int left = 1,n = 0;n < left && count < MOST_SECTORS;n++) {
        if (at + SECTOR_HEADER > (uint32_t)size || p + SECTOR_HEADER > end) break;
        if (n == 0) left = p[4] | (p[5] << 8);
        const int has = p[14] | (p[15] << 8);
        if (left == 0 || p + SECTOR_HEADER + has > end) break;
        SECTOR *s = &sectors[count];
        memcpy(s->id,p,4);
        s->data = p + SECTOR_HEADER;s->size = has;
        s->isDeleted = p[7] != 0;s->isBad = p[8] == 0xB0 || p[8] == 0xA0;
        used += has + 66;
        if (used > MOST_TRACK) break;                                               // (Bad)
        if (isAll || (!(p[6] & 0x40) && has > 0)) count++;
        p += SECTOR_HEADER + has;
    }
    return count;
}

/**
 * @brief      A .2d, as a .d88.
 */
static uint8_t *_From2D(const uint8_t *data,int size,int *newSize) {
    *newSize = HEADER + TRACKS_2D * 16 * (SECTOR_HEADER + 256);
    uint8_t *d = _Allocate(*newSize),*p = d + HEADER;
    if (d == NULL) return NULL;
    _PutLong(d + 0x1C,*newSize);
    for (int t = 0;t < TRACKS_2D;t++) {
        _PutLong(d + 0x20 + t * 4,p - d);
        for (int s = 0;s < 16;s++) {
            const int at = t * SIZE_2D + s * 256;
            p[0] = t >> 1;p[1] = t & 1;p[2] = s + 1;p[3] = 1;p[4] = 16;p[15] = 1;
            if (at + 256 <= size) memcpy(p + SECTOR_HEADER,data + at,256);
            p += SECTOR_HEADER + 256;
        }
    }
    return d;
}

static uint8_t *_Track(const FDCDISK *d,int n) { return d->data + ((n & 1) * d->tracks + (n >> 1)) * d->trackSize; }

/**
 * @brief      Make all of a .d88 again, from what is on the disk.
 */
static bool _Remake(int drive) {
    const FDCDISK *d = &MCHDisks()->disk[drive];
    int size = HEADER;
    for (int t = 0;t < d->tracks * 2;t++) {
        const int count = _TakeTrack(_Track(d,t),d->trackSize);
        for (int i = 0;i < count;i++) size += SECTOR_HEADER + sectors[i].size;
    }
    uint8_t *new = _Allocate(size),*p = new + HEADER;
    if (new == NULL) return false;
    memcpy(new,file[drive],0x1C);_PutLong(new + 0x1C,size);
    for (int t = 0;t < d->tracks * 2 && t < 164;t++) {
        const int count = _TakeTrack(_Track(d,t),d->trackSize);
        if (count > 0) _PutLong(new + 0x20 + t * 4,p - new);
        for (int i = 0;i < count;i++) {
            const SECTOR *s = &sectors[i];
            memcpy(p,s->id,4);p[4] = count;p[7] = s->isDeleted ? 0x10 : 0;p[8] = s->isBad ? 0xB0 : p[7];p[14] = s->size;p[15] = s->size >> 8;
            memcpy(p + SECTOR_HEADER,s->data,s->size);
            p += SECTOR_HEADER + s->size;
        }
    }
    free(file[drive]);
    file[drive] = new;fileSize[drive] = size;
    return true;
}

/**
 * @brief      A track's sectors to their places in the file. h is -1 to only look.
 *
 * @return     false if it hasn't the same sectors
 */
static bool _SaveTrack(int drive,int t,int32_t h,bool *ok) {
    static uint8_t ids[MOST_SECTORS][4];
    static uint8_t *places[MOST_SECTORS];
    static int sizes[MOST_SECTORS];
    const FDCDISK *d = &MCHDisks()->disk[drive];
    const int had = _Sectors(file[drive],fileSize[drive],t,false);
    for (int i = 0;i < had;i++) { memcpy(ids[i],sectors[i].id,4);places[i] = sectors[i].data;sizes[i] = sectors[i].size; }
    const int count = _TakeTrack(_Track(d,t),d->trackSize);
    if (count != had) return false;
    for (int i = 0;i < count;i++) if (memcmp(ids[i],sectors[i].id,4) != 0 || sizes[i] != sectors[i].size) return false;
    for (int i = 0;i < count && h >= 0 && *ok;i++) {
        if (memcmp(places[i],sectors[i].data,sizes[i]) == 0) continue;
        memcpy(places[i],sectors[i].data,sizes[i]);
        const int at = is2D[drive] ? t * SIZE_2D + (ids[i][2] - 1) * 256 : places[i] - file[drive];
        *ok = FSSeek(h,at) >= 0 && FSWrite(h,places[i],sizes[i]) == sizes[i];
    }
    return true;
}

static void _Save(int drive) {
    FDCDISK *d = &MCHDisks()->disk[drive];
    if (d->data == NULL) return;
    bool isChanged = false,ok = true,isSame = true;
    for (int t = 0;t < d->tracks * 2;t++) if (d->isChanged[t & 1][t >> 1]) { isChanged = true;isSame &= _SaveTrack(drive,t,-1,&ok); }
    if (!isChanged) return;
    if (!isFromPC[drive]) {
        if (!isSame && is2D[drive]) { LOG("%s can't have what it has been formatted to",where[drive]);ok = false; }
        else if (!isSame && !_Remake(drive)) ok = false;
        const int32_t h = !ok ? -1 : FSOpenMode(where[drive],isSame ? FSMODE_READ | FSMODE_WRITE : FSMODE_WRITE | FSMODE_CREATE);
        if (h >= 0 && !isSame) ok = FSWrite(h,file[drive],fileSize[drive]) == fileSize[drive];
        for (int t = 0;t < d->tracks * 2 && h >= 0 && isSame && ok;t++) if (d->isChanged[t & 1][t >> 1]) _SaveTrack(drive,t,h,&ok);
        if (h >= 0) FSClose(h);
        if (h < 0 || !ok) { LOG("Can't write to %s",where[drive]);d->isProtected = true; }
    }
    memset(d->isChanged,0,sizeof(d->isChanged));
}

bool DSKInsertData(int drive,const char *name,const uint8_t *data,int size) {
    FDC *f = MCHDisks();
    FDCDISK new = { NULL };
    uint8_t *copy = NULL;
    int copySize = 0;
    const bool isNone = name[0] == '\0',isPlain = !isNone && size >= SIZE_2D && size % SIZE_2D == 0 && size <= TRACKS_2D * SIZE_2D;
    if (!isNone) {
        if (isPlain) copy = _From2D(data,size,&copySize);
        else {
            if (size < HEADER || data[0x1B] > 0x30) return false;
            copySize = _Long(data + 0x1C);
            if (copySize < HEADER || copySize > size) copySize = size;              // (There can be another disk after it.)
            copy = _Allocate(copySize);
            if (copy != NULL) memcpy(copy,data,copySize);
        }
        if (copy == NULL) return false;
        new.tracks = 42;new.sides = 2;new.isHigh = copy[0x1B] == 0x20;new.trackSize = new.isHigh ? TRACK_SIZE_HIGH : TRACK_SIZE;
        new.isProtected = copy[0x1A] != 0;
        for (int t = 0;t < 164;t++) {
            const int count = _Sectors(copy,copySize,t,false);
            if (count == 0) continue;
            if ((t >> 1) >= new.tracks) new.tracks = (t >> 1) + 1;
            const int needs = _Needs(sectors,count);
            if (needs > new.trackSize) new.trackSize = needs;
        }
        if (new.tracks > FDC_MOST_TRACKS) new.tracks = FDC_MOST_TRACKS;
        if (new.trackSize > MOST_TRACK || (new.data = _Allocate(2 * new.tracks * new.trackSize)) == NULL) { free(copy);return false; }
        for (int t = 0;t < new.tracks * 2;t++) {
            const int count = (t < 164) ? _Sectors(copy,copySize,t,false) : 0;
            _MakeTrack(_Track(&new,t),new.trackSize,sectors,count);
        }
    }
    _Save(drive);
    if (FDCIsBusy(f)) FDCReset(f);                                                  // (It has a pointer to the old one.)
    free(f->disk[drive].data);free(file[drive]);
    f->disk[drive] = new;
    file[drive] = copy;fileSize[drive] = copySize;is2D[drive] = isPlain;isFromPC[drive] = true;
    snprintf(where[drive],sizeof(where[drive]),"%s",name);
    return true;
}

bool DSKInsert(int drive,const char *name) {
    if (name[0] == '\0') return DSKInsertData(drive,"",NULL,0);
    const int32_t h = STGIsAvailable() ? FSOpenMode((char *)name,FSMODE_READ) : -1;
    if (h < 0) return false;
    const int32_t size = FSSize(h);
    uint8_t *data = (size > 0 && size <= MOST_DATA) ? _Allocate(size) : NULL;
    const bool ok = data != NULL && FSRead(h,data,size) == size;
    FSClose(h);
    const bool isIn = ok && DSKInsertData(drive,name,data,size);
    free(data);
    if (!isIn) return false;
    isFromPC[drive] = false;
    FSOBJECTINFO info;
    if (FSStatus((char *)name,&info) == 0 && info.isProtected) MCHDisks()->disk[drive].isProtected = true;
    return true;
}

void DSKUpdate(void) {
    static int quiet = 0;
    quiet = DSKIsBusy() ? 0 : quiet + 1;
    if (quiet == SAVE_FRAMES) DSKSave();
}
void DSKSave(void) { for (int i = 0;i < MCH_DRIVES;i++) _Save(i); }
