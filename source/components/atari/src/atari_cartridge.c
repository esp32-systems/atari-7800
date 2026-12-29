// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      atari_cartridge.c
//      Purpose :   Reading a cartridge's file, and finding out what it is
//      Date :      28th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      A 7800's file has a header of 128 bytes :
//
//          0           Its version
//          1-9         "ATARI7800"
//          17-48       The title
//          49-52       How long the program is (high byte first, as all are)
//          53-54       What the board has : PRO_xxx in atari_local.h
//          55, 56      What is plugged in on the left, and right
//          57          Bit 0 : PAL
//
//      A 2600's has none, and vcs_known.c works it out. Either can be in a ZIP. A file without a header that is as a 7800's is at its end (the
//      console looks for that) is taken to be one.
//

#include <stdlib.h>
#include <strings.h>
#include "atari_local.h"
#include "storage_module.h"
#include "archive_module.h"

#define HEADER          (128)
#define READ_SIZE       (65536)
#define MOST_FILE       (4 * 1024 * 1024)
#define ROMS            STG_ROMS "atari-7800/"

CARTRIDGE cartridge;
uint8_t *cartRAM;
static uint8_t *image = NULL;
static uint8_t nothing[256];                                                        // Something for the boards to read, when there isn't one
static char where[FS_MAXFILENAMESIZE+1] = "";
static char problem[96] = "";

static void *_Allocate(int size) {
    #ifdef RUNTIME
    return calloc(1,size);
    #else
    return heap_caps_calloc(1,size,MALLOC_CAP_8BIT | MALLOC_CAP_SPIRAM);
    #endif
}

static void _Remove(void) {
    cartridge = (CARTRIDGE){ .data = nothing,.size = sizeof(nothing),.ports = { PORT_JOYSTICK,PORT_JOYSTICK } };
    where[0] = '\0';
}

bool CARInitialise(void) {
    cartRAM = _Allocate(CART_RAM);
    _Remove();
    return cartRAM != NULL;
}

const char *CARWhere(void) { return where; }
const char *CARProblem(void) { return problem; }
static bool _Fails(const char *why) { snprintf(problem,sizeof(problem),"%s",why);return false; }

static uint32_t _Check(const uint8_t *data,int size) {
    uint32_t crc = 0xFFFFFFFF,table[16];
    for (uint32_t i = 0;i < 16;i++) { table[i] = i;for (int b = 0;b < 4;b++) table[i] = (table[i] >> 1) ^ ((table[i] & 1) ? 0xEDB88320 : 0); }
    for (int i = 0;i < size;i++) { crc ^= data[i];crc = (crc >> 4) ^ table[crc & 15];crc = (crc >> 4) ^ table[crc & 15]; }
    return ~crc;
}

const char *CARBoard(void) {
    static char name[64];
    if (!cartridge.isIn) return "None";
    if (cartridge.system == SYSTEM_2600) return vcsBoards[cartridge.board].name;
    const int b = cartridge.board;
    snprintf(name,sizeof(name),"%s%s%s%s",(b & PRO_ACTIVISION) ? "Activision" : (b & PRO_ABSOLUTE) ? "Absolute" : (b & PRO_SUPERGAME) ? "SuperGame" : "Linear",
             (b & PRO_BANKSETS) ? ", banksets" : "",(b & (PRO_RAM_4000 | PRO_MIRROR_RAM | PRO_HALT_RAM)) ? ", RAM" : "",
             (b & (PRO_POKEY_4000 | PRO_POKEY_440 | PRO_POKEY_450 | PRO_POKEY_800)) ? ", POKEY" : "");
    return name;
}

static bool _Has(const char *name,const char *word) {
    const char *slash = strrchr(name,'/');
    for (const char *p = (slash == NULL) ? name : slash;*p != '\0';p++) if (strncasecmp(p,word,strlen(word)) == 0) return true;
    return false;
}

/**
 * @brief      Many files say in their name whose television they are for. (PAL60 is a PAL one's colours, with as many lines as NTSC.)
 */
static void _RegionOf(CARTRIDGE *c,const char *name) {
    static const struct { const char *word;int region; } words[] = {
        { "SECAM",REGION_SECAM },{ "(NTSC",REGION_NTSC },{ "_NTSC",REGION_NTSC },{ "-NTSC",REGION_NTSC },{ "PAL-M",REGION_NTSC },{ "PAL60",REGION_PAL },{ "PAL-60",REGION_PAL },
        { "(PAL",REGION_PAL },{ "_PAL",REGION_PAL },{ "-PAL",REGION_PAL },{ "PAL)",REGION_PAL }
    };
    for (int i = 0;i < (int)(sizeof(words) / sizeof(words[0]));i++)
        if (_Has(name,words[i].word)) { c->region = words[i].region;c->isRegionKnown = true;return; }
}

static bool _Is7800(const uint8_t *data,int size) {
    if (size < 0x4000 || size % 0x1000 != 0) return false;
    const uint8_t *end = data + size;
    const int entry = end[-4] | (end[-3] << 8);
    return end[-8] == 0xFF && ((end[-7] & 15) == 3 || (end[-7] & 15) == 7) && (end[-7] >> 4) >= 4 && entry >= 0x4000 && (end[-1] != 0xFF || end[-2] != 0xFF) &&
           (0x10000 - size > 0x4000 ? entry >= 0x10000 - size : true) && size >= 0x4000 && size != 0x10000;
}

static int _PortOf(int kind,bool isLeft) {
    static const uint8_t ports[] = { PORT_NOTHING,PORT_JOYSTICK,PORT_GUN,PORT_PADDLES,PORT_TRACKBALL,PORT_JOYSTICK,PORT_DRIVING,PORT_KEYPAD,PORT_TRACKBALL,PORT_TRACKBALL };
    const int port = (kind < (int)sizeof(ports)) ? ports[kind] : PORT_JOYSTICK;
    return (port == PORT_NOTHING) ? PORT_JOYSTICK : port;                           // (Old headers don't say.)
}

/**
 * @brief      Whether there could be a reset vector before a place in it
 */
static bool _Starts(const CARTRIDGE *c,int end) {
    const int entry = c->data[end - 4] | (c->data[end - 3] << 8);
    return entry >= 0x4000 && entry < 0xFFF0;
}

static void _Reverse(uint8_t *d,int count) { for (int i = 0,j = count - 1;i < j;i++,j--) { const uint8_t t = d[i];d[i] = d[j];d[j] = t; } }

/**
 * @brief      Many files have a header that is wrong. This puts right what the program itself shows to be : where its vectors are.
 */
static void _Mend(CARTRIDGE *c) {
    static const uint32_t withRAM[] = { 0x65C6DF3F,0x8981B531,0x3B1F2F47 };                              // Summer Games, Winter Games and Impossible Mission, which have some at 4000
    const int choosing = PRO_SUPERGAME | PRO_ACTIVISION | PRO_ABSOLUTE;
    const int size = c->size;
    if (size == 9 * 0x4000 && !_Starts(c,size) && _Starts(c,size - 0x4000)) {       // Its first bank is at the end. (The Cuttle Cart 2 wants that.)
        _Reverse(c->data,size - 0x4000);_Reverse(c->data + size - 0x4000,0x4000);_Reverse(c->data,size);
    }
    if (size == 0x10000 && (c->board & PRO_ABSOLUTE)) c->board &= ~(PRO_ACTIVISION | PRO_SUPERGAME);
    if (size == 0x20000 && !(c->board & PRO_BANKSETS)) {
        if (_Starts(c,size) && (c->board & PRO_ACTIVISION) && (c->board & PRO_SUPERGAME)) c->board = PRO_SUPERGAME | PRO_RAM_4000; // (Impossible Mission)
        else if (!_Starts(c,size) && _Starts(c,size - 0x2000)) c->board = (c->board & ~choosing) | PRO_ACTIVISION;
        const uint32_t check = _Check(c->data,size);
        for (int i = 0;i < 3;i++) if (check == withRAM[i]) c->board |= PRO_RAM_4000;
    }
    if (!(c->board & choosing) && (size == 0x8000 || size == 0xC000) && !_Starts(c,size) && _Starts(c,size - 0x4000)) {
        const uint8_t *last = c->data + size - 0x4000;                              // 16K of nothing after it
        if (memcmp(last,last + 1,0x3FFF) == 0) c->size -= 0x4000;
    }
}

static bool _Read7800(CARTRIDGE *c,const uint8_t *data,int size) {
    c->system = SYSTEM_7800;c->isRegionKnown = true;
    c->ports[0] = c->ports[1] = PORT_JOYSTICK;
    if (memcmp(data + 1,"ATARI7800",9) == 0) {
        c->board = (data[53] << 8) | data[54];
        memcpy(c->title,data + 17,32);
        c->region = (data[57] & 1) ? REGION_PAL : REGION_NTSC;                      // (Some say FF : the console it is for isn't known.)
        if (data[57] == 0xFF) c->region = REGION_NTSC;
        c->ports[0] = _PortOf(data[55],true);c->ports[1] = _PortOf(data[56],false);
        c->data += HEADER;c->size = size -= HEADER;
        if ((c->board & 0x00FF) == 0xFF) c->board = 0;
        _Mend(c);size = c->size;
    } else c->board = 0;
    if (c->board & (PRO_SOUPER | PRO_YM2151)) return _Fails((c->board & PRO_SOUPER) ? "The Souper board isn't done" : "Its sound chip (YM2151) isn't done, so it wouldn't be heard");
    if (size > 0xC000 && !(c->board & (PRO_SUPERGAME | PRO_ACTIVISION | PRO_ABSOLUTE | PRO_BANKSETS))) c->board |= (size == 0x10000) ? PRO_ABSOLUTE : PRO_SUPERGAME;
    if (size < 0x100) return _Fails("It has nothing in it");
    return true;
}

static bool _Read2600(CARTRIDGE *c,const char *name) {
    c->system = SYSTEM_2600;
    if (c->size > 0x1000 && c->size % 0x1000 == 0 && memcmp(c->data,c->data + 0x1000,c->size - 0x1000) == 0) c->size = 0x1000; // The same 4K, several times
    c->board = VCSGuessBoard(c->data,c->size);
    if (c->board < 0) return _Fails(vcsWhy);
    VCSGuessPorts(name,c->data,c->size,c->ports);
    return true;
}

/**
 * @brief      The games for a light gun are few, and old headers say that they are for paddles or sticks.
 */
static void _FindGun(CARTRIDGE *c,const char *name) {
    static const char *const games[] = { "alien brigade","barnyard blaster","crossbow","meltdown","sentinel" };
    if (_Has(name,"joystick")) return;
    for (int i = 0;i < 5;i++) if (_Has(name,games[i])) { c->ports[0] = PORT_GUN;c->ports[1] = PORT_JOYSTICK; }
}

static bool _IsWanted(const char *name,uint32_t size) {
    static const char *const types[] = { ".a26",".a78",".bin",".rom",".sc" };
    const char *type = strrchr(name,'.');
    for (int i = 0;i < 5 && type != NULL;i++) if (strcasecmp(type,types[i]) == 0) return true;
    return false;
}

bool CARInsertData(const char *name,const uint8_t *data,int size) {
    if (size > HEADER && memcmp(data,"PK\x03\x04",4) == 0) {
        ARCENTRY entry;
        if (!ARCFind(data,size,0,_IsWanted,&entry)) return _Fails("There is no cartridge in the ZIP");
        uint8_t *file = ARCExtract(data,size,&entry);
        if (file == NULL) return _Fails("The ZIP is damaged");
        const bool ok = (entry.size < 4 || memcmp(file,"PK\x03\x04",4) != 0) && CARInsertData(name,file,entry.size);
        free(file);
        return ok;
    }
    if (size < 64) return _Fails("There is nothing in it");
    if (size > MOST_FILE) return _Fails("It is too big to be a cartridge");
    CARTRIDGE c = { .isIn = true,.region = REGION_NTSC };
    if ((size & 0xFFF) == HEADER && data[1] != 'A' && _Is7800(data + HEADER,size - HEADER)) { data += HEADER;size -= HEADER; } // Its header is empty
    const bool isHeader = size > HEADER && memcmp(data + 1,"ATARI7800",9) == 0;
    const int extra = isHeader ? HEADER : 0;
    size -= extra;
    int whole = (size + 0xFF) & ~0xFF;                                              // Some have a few bytes too few,
    if (size < 256) whole = size;
    if (size > 0x800 && (size & 0xFFF) >= 1 && (size & 0xFFF) <= 8) whole = size & ~0xFFF; // or too many
    int spare = 0;
    if (isHeader && size > 0x1000 && size % 0x1000 == HEADER) {                     // 128 too many. They are at the end if its vectors are before them (that
        size -= HEADER;whole = size;                                                // for interrupts is at F000 or above), or else it has two headers.
        const uint8_t *end = data + extra + size;
        if (end[-3] < 0x40 || end[-1] < 0x40 || (end[-3] == 0xFF && end[-4] == 0xFF)) spare = HEADER;
    }
    const bool isLate = isHeader && size < whole && size > 0x1000 && data[extra + size - 3] >= 0x40 && data[extra + size - 3] != 0xFF; // Its start is what is missing.
    whole += extra;
    uint8_t *copy = _Allocate(whole);
    if (copy == NULL) return _Fails("There is no memory for it");
    memcpy(copy,data,extra);
    if (isLate) memcpy(copy + whole - size,data + extra,size);
    else memcpy(copy + extra,data + extra + spare,(size < whole - extra) ? size : whole - extra);
    c.data = copy;c.size = whole;
    c.check = _Check(data,size + extra + spare);
    _RegionOf(&c,name);
    const CARTRIDGE kept = c;
    const bool ok = (isHeader || _Is7800(copy,whole)) ? _Read7800(&c,copy,whole) : _Read2600(&c,name);
    if (!ok) { free(copy);return false; }
    const bool isPAL = kept.isRegionKnown && kept.region == REGION_PAL && !_Has(name,"PAL60"); // Many headers say NTSC when it isn't : nobody filled that in.
    if (c.system == SYSTEM_7800 && kept.isRegionKnown && (!isHeader || isPAL)) c.region = kept.region;
    if (c.system == SYSTEM_7800) _FindGun(&c,name);
    free(image);image = copy;
    cartridge = c;
    snprintf(where,sizeof(where),"%s",name);
    return true;
}

static uint8_t *_ReadFile(const char *name,int32_t *size) {
    const int32_t h = FSOpenMode((char *)name,FSMODE_READ);
    if (h < 0) return NULL;
    *size = FSSize(h);
    uint8_t *data = (*size > 0 && *size <= MOST_FILE) ? _Allocate(*size) : NULL;
    bool ok = data != NULL;
    for (int32_t at = 0;at < *size && ok;at += READ_SIZE) {
        const int32_t count = (*size - at < READ_SIZE) ? *size - at : READ_SIZE;
        STGLoading();                                                               // Flash the LED
        ok = FSRead(h,data + at,count) == count;
    }
    FSClose(h);
    if (!ok) { free(data);data = NULL; }
    return data;
}

bool CARInsert(const char *name) {
    int32_t size;
    if (name[0] == '\0') { _Remove();return true; }
    uint8_t *data = _ReadFile(name,&size);
    if (data == NULL) return _Fails("It can't be read");
    const bool ok = CARInsertData(name,data,size);
    free(data);
    return ok;
}

/**
 * @brief      The console's own ROM. On the PC it may be beside the program instead of on the storage.
 */
uint8_t *CARReadROM(const char *const names[],int *size) {
    char name[FS_MAXFILENAMESIZE * 4];
    for (int i = 0;names[i] != NULL;i++) {
        int32_t got = 0;
        snprintf(name,sizeof(name),ROMS "%s",names[i]);
        uint8_t *data = STGIsAvailable() ? _ReadFile(name,&got) : NULL;
        #ifdef RUNTIME
        if (data == NULL) {
            snprintf(name,sizeof(name),"%sroms/atari-7800/%s",SYSProgramDirectory(),names[i]);
            FILE *f = fopen(name,"rb");
            if (f != NULL) { data = malloc(0x10000);got = (data == NULL) ? 0 : (int32_t)fread(data,1,0x10000,f);fclose(f); }
        }
        #endif
        if (data != NULL) { *size = got;return data; }
    }
    return NULL;
}
