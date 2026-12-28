// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      vcs_banks.c
//      Purpose :   The boards in the 2600's cartridges
//      Date :      28th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      The cartridge has 4K of addresses, and no write line, so a board changes banks when an address is used ("hot"). RAM has one
//      place to read it and another to write it. A page with something hot in it, or where RAM is written, is NULL in vcsRead[], and
//      comes to read() or write().
//
//      To add one : a row in vcsBoards[], and what it looks like in VCSGuessBoard().
//

#include "atari_local.h"

#define ROM(offset)     (cartridge.data + (offset) % cartridge.size)
#define PAGE(a)         (((a) >> 8) & 0x1F)

static int bankSize,hotFirst,hotBanks,ramSize;                                      // Of the ordinary boards

/**
 * @brief      Part of the cartridge's ROM. address is 0x1000 to 0x1FFF
 */
static void KEEPINRAM(_Map)(int address,int size,const uint8_t *from) {
    for (int i = 0;i < size;i += 256) vcsRead[PAGE(address + i)] = from + i;
}
static int _Whole(uint32_t a) { return ROM(vcsBank * 0x1000)[a & 0xFFF]; }

// *******************************************************************************************
//
//              Those whose 4Ks each have an address : F8, F6, F4, FA, EF, DF, BF, and with RAM
//
// *******************************************************************************************

/**
 * @brief      RAM is at the start of every bank : first where it is written, then where it is read. ramSize is of each. 128 bytes leave half a page each.
 */
static void KEEPINRAM(_Bank)(int bank) {
    vcsBank = bank;
    const uint8_t *from = ROM(bank * 0x1000);
    _Map(0x1000,0xF00,from);                                                        // (The last page has what is hot.)
    if (ramSize == 128) vcsRead[PAGE(0x1000)] = NULL;
    if (ramSize == 256) { vcsRead[PAGE(0x1000)] = NULL;vcsRead[PAGE(0x1100)] = cartRAM; }
}
static inline void _Hot(uint32_t a) {
    const int n = (int)(a & 0xFFF) - hotFirst;
    if (n >= 0 && n < hotBanks) _Bank(n);
}
static int KEEPINRAM(_BankRead)(uint32_t a) {
    if (ramSize != 0 && a < 0x1000 + ramSize * 2) {
        const int at = a & (ramSize - 1);
        if (a < 0x1000 + ramSize) { cartRAM[at] = c65.bus;return -1; }              // Reading where it is written writes rubbish.
        return cartRAM[at];
    }
    const int d = ROM(vcsBank * 0x1000)[a & 0xFFF];
    if (a >= 0x1F00) _Hot(a);
    return d;
}
static void KEEPINRAM(_BankWrite)(uint32_t a,uint8_t d) {
    if (a < 0x1000 + ramSize) cartRAM[a & (ramSize - 1)] = d;
    if (a >= 0x1F00) _Hot(a);
}

/**
 * @brief      A real one starts with any bank. start is the usual one, but if that doesn't say where to begin, the first that does, or else 0
 */
static int _FirstBank(int start) {
    const int banks = cartridge.size / 0x1000;
    if (start < banks && (cartridge.data[start * 0x1000 + 0xFFD] & 0x10)) return start;
    for (int i = 0;i < banks;i++) if (cartridge.data[i * 0x1000 + 0xFFD] & 0x10) return i;
    return 0;
}
static void _Banks(int first,int banks,int ram,int start) {
    hotFirst = first;hotBanks = banks;ramSize = ram;
    _Bank(_FirstBank(start));
}
static void _F8(void) { _Banks(0xFF8,2,0,1); }
static void _F8SC(void) { _Banks(0xFF8,2,128,1); }
static void _F6(void) { _Banks(0xFF6,4,0,0); }
static void _F6SC(void) { _Banks(0xFF6,4,128,0); }
static void _F4(void) { _Banks(0xFF4,8,0,0); }
static void _F4SC(void) { _Banks(0xFF4,8,128,0); }
static void _FA(void) { _Banks(0xFF8,3,256,2); }
static void _FA2(void) { _Banks(0xFF5,cartridge.size / 0x1000,256,0); }
static void _EF(void) { _Banks(0xFE0,16,0,1); }
static void _EFSC(void) { _Banks(0xFE0,16,128,1); }
static void _DF(void) { _Banks(0xFC0,32,0,15); }
static void _DFSC(void) { _Banks(0xFC0,32,128,15); }
static void _BF(void) { _Banks(0xF80,64,0,1); }
static void _BFSC(void) { _Banks(0xF80,64,128,1); }

//
//      2K and 4K. Smaller ones are there again and again.
//
static void _Plain(void) { for (int a = 0x1000;a < 0x2000;a += 256) vcsRead[PAGE(a)] = ROM(a & 0xFFF); }
static int _PlainRead(uint32_t a) { return ROM(a & 0xFFF)[0]; }
static void _Small(void) { if (cartridge.size >= 256) _Plain(); }                   // (One of 128 bytes is read one at a time.)

//
//      CommaVid : 1K of RAM, then where it is written, then 2K of ROM. A file of 4K has what was in the RAM first.
//
static void _CV(void) {
    if (cartridge.size > 0x800) memcpy(cartRAM,cartridge.data,0x400);
    for (int i = 0;i < 4;i++) { vcsRead[PAGE(0x1000 + i * 256)] = cartRAM + i * 256;vcsWrite[PAGE(0x1400 + i * 256)] = cartRAM + i * 256; }
    _Map(0x1800,0x800,cartridge.data + cartridge.size - 0x800);
}
static int _Nothing(uint32_t a) { return -1; }

//
//      Megaboy (F0) : one hot address, that goes to the next of 16.
//
static void _F0(void) { _Banks(0xFF0,0,0,15); }
static int _F0Read(uint32_t a) { const int d = _Whole(a);if (a == 0x1FF0) _Bank((vcsBank + 1) & 15);return d; }
static void _F0Write(uint32_t a,uint8_t d) { if (a == 0x1FF0) _Bank((vcsBank + 1) & 15); }

// *******************************************************************************************
//
//                              Parker Brothers (E0) and M Network (E7)
//
// *******************************************************************************************

static uint8_t slices[4];

static void _E0Set(int n,int bank) { slices[n] = bank;vcsBank = bank;_Map(0x1000 + n * 0x400,(n == 3) ? 0x300 : 0x400,ROM(bank * 0x400)); }
static void _E0(void) { for (int i = 0;i < 4;i++) _E0Set(i,(i == 3) ? 7 : 4 + i); }
static void _E0Write(uint32_t a,uint8_t d) { if (a >= 0x1FE0 && a < 0x1FF8) _E0Set((a - 0x1FE0) >> 3,a & 7); }
static int _E0Read(uint32_t a) { _E0Write(a,0);return ROM(7 * 0x400)[a & 0x3FF]; }

//
//      E7 : 2K banks at the start, of which the last can be 1K of RAM instead, and 256 bytes more of it at 0x1800, one of 4.
//
static bool isLowRAM;
static int highRAM;
static void _E7Set(int bank) {
    const int last = cartridge.size / 0x800 - 1;
    vcsBank = bank;isLowRAM = bank == 7;
    for (int i = 0;i < 4;i++) vcsWrite[PAGE(0x1000 + i * 256)] = isLowRAM ? cartRAM + i * 256 : NULL;
    if (isLowRAM) for (int i = 0;i < 4;i++) { vcsRead[PAGE(0x1000 + i * 256)] = NULL;vcsRead[PAGE(0x1400 + i * 256)] = cartRAM + i * 256; }
    else _Map(0x1000,0x800,ROM((last == 7) ? bank * 0x800 : (bank & last) * 0x800));
}
static void _E7High(int bank) {
    highRAM = bank;
    vcsWrite[PAGE(0x1800)] = cartRAM + 0x400 + bank * 256;vcsRead[PAGE(0x1900)] = cartRAM + 0x400 + bank * 256;
}
static void _E7(void) { _E7Set(0);_E7High(0);_Map(0x1A00,0x500,ROM(cartridge.size - 0x600)); }
static void _E7Hot(uint32_t a) {
    if (a >= 0x1FE0 && a <= 0x1FE7) _E7Set(a & 7);
    if (a >= 0x1FE8 && a <= 0x1FEB) _E7High(a & 3);
}
static int _E7Read(uint32_t a) { _E7Hot(a);return (a >= 0x1A00) ? ROM(cartridge.size - 0x800)[a & 0x7FF] : -1; }
static void _E7Write(uint32_t a,uint8_t d) { _E7Hot(a); }

// *******************************************************************************************
//
//          Tigervision (3F), with RAM (3E), and others whose banks are chosen by an address that isn't theirs
//
// *******************************************************************************************

static void _3FSet(int bank) {
    bank %= cartridge.size / 0x800;vcsBank = bank;
    _Map(0x1000,0x800,ROM(bank * 0x800));
    for (int i = 0;i < 4;i++) vcsWrite[PAGE(0x1400 + i * 256)] = NULL;
}
static void _3F(void) { _Map(0x1800,0x800,ROM(cartridge.size - 0x800));_3FSet(0); }
static void _3FLow(uint32_t a,int d) { if (a <= 0x3F && d >= 0) _3FSet(d); }
static void _3ELow(uint32_t a,int d) {
    if (d < 0 || (a != 0x3E && a != 0x3F)) return;
    if (a == 0x3F) { _3FSet(d);return; }
    uint8_t *ram = cartRAM + (d * 0x400) % CART_RAM;
    for (int i = 0;i < 4;i++) { vcsRead[PAGE(0x1000 + i * 256)] = ram + i * 256;vcsRead[PAGE(0x1400 + i * 256)] = NULL;vcsWrite[PAGE(0x1400 + i * 256)] = ram + i * 256; }
}

static void _4K(int bank) { bank %= cartridge.size / 0x1000;vcsBank = bank;_Map(0x1000,0x1000,ROM(bank * 0x1000)); }
static void _UA(void) { _4K(0); }
static void _UALow(uint32_t a,int d) { if ((a & 0x1260) == 0x220) _4K(0);if ((a & 0x1260) == 0x240) _4K(1); }
static void _0840Low(uint32_t a,int d) { if ((a & 0x1840) == 0x800) _4K(0);if ((a & 0x1840) == 0x840) _4K(1); }
static void _SB(void) { _4K(cartridge.size / 0x1000 - 1); }
static void _SBLow(uint32_t a,int d) { if (a & 0x800) _4K(a & (cartridge.size / 0x1000 - 1)); }
static void _X07Low(uint32_t a,int d) {
    if ((a & 0x180F) == 0x080D) _4K((a >> 4) & 15);
    else if ((a & 0x1880) == 0 && vcsBank >= 14) _4K((a & 0x40) ? 15 : 14);
}
static void _Pick(void) {                                                           // Many games in one : each time it is turned on, the next
    static int next = 0;
    const int games = cartridge.size / 0x1000;
    _4K(next++ % games);
}

// *******************************************************************************************
//
//                                    Pitfall II's chip (DPC)
//
// *******************************************************************************************

//
//      8 counters that point into 2K of pictures, from the end. Each read gives a byte and moves one on. Each has a flag, set when its low byte
//      passes "top" and cleared when it passes "bottom", which cuts a picture off. The last three can be clocked by the chip's own oscillator
//      instead, and their flags are then three square waves, for music. There is a random number too.
//
#define DPC_CLOCK       (21000)                                                     // Its oscillator, nearly
#define DPC_PICTURES    (0x2000)
static struct { uint8_t top,bottom,flag;uint16_t counter;bool isMusic; } fetch[8];
static uint8_t dpcRandom;
static uint32_t dpcAt;                                                              // The music is worked out as far as this
static uint32_t dpcPart;

static uint8_t _DPCLevel(void) {
    static const uint8_t levels[8] = { 0,4,5,9,6,10,11,15 };
    return levels[(fetch[5].isMusic && fetch[5].flag ? 1 : 0) | (fetch[6].isMusic && fetch[6].flag ? 2 : 0) | (fetch[7].isMusic && fetch[7].flag ? 4 : 0)];
}

static void _DPCMusic(void) {
    dpcPart += (c65.cycle - dpcAt) * (DPC_CLOCK / 100);dpcAt = c65.cycle;
    const uint32_t clocks = dpcPart / (MCHRate() / 100);
    dpcPart %= MCHRate() / 100;
    if (clocks == 0) return;
    for (int i = 5;i < 8;i++) {
        if (!fetch[i].isMusic) continue;
        const int round = fetch[i].top + 1;
        int low = fetch[i].counter & 0xFF;
        low = (fetch[i].top == 0) ? 0 : (low % round - (int)(clocks % round) + round) % round;
        if (low <= fetch[i].bottom) fetch[i].flag = 0; else if (low <= fetch[i].top) fetch[i].flag = 0xFF;
        fetch[i].counter = (fetch[i].counter & 0x700) | low;
    }
    static uint8_t last = 0;
    const uint8_t level = _DPCLevel();
    if (level != last) { last = level;AUDWrite(AUD_DPC,level,c65.cycle); }
}

static uint8_t _Mirror(uint8_t d) { uint8_t r = 0;for (int i = 0;i < 8;i++) if (d & (1 << i)) r |= 0x80 >> i;return r; }

static int _DPCRead(uint32_t a) {
    if (a >= 0x1080) return _BankRead(a);
    dpcRandom = (dpcRandom << 1) | (!(((dpcRandom >> 7) ^ (dpcRandom >> 5) ^ (dpcRandom >> 4) ^ (dpcRandom >> 3)) & 1));
    if (a >= 0x1040) return _BankRead(a);
    const int n = a & 7;
    _DPCMusic();
    const int low = fetch[n].counter & 0xFF;
    if (low == fetch[n].top) fetch[n].flag = 0xFF; else if (low == fetch[n].bottom) fetch[n].flag = 0;
    const uint8_t d = cartridge.data[DPC_PICTURES + 0x7FF - fetch[n].counter],f = fetch[n].flag;
    uint8_t out = 0;
    switch ((a >> 3) & 7) {
        case 0: out = (n < 4) ? dpcRandom : _DPCLevel();break;
        case 1: out = d;break;
        case 2: out = d & f;break;
        case 3: out = ((d << 4) | (d >> 4)) & f;break;
        case 4: out = _Mirror(d) & f;break;
        case 5: out = ((d >> 1) | (d << 7)) & f;break;
        case 6: out = ((d << 1) | (d >> 7)) & f;break;
        case 7: out = f;break;
    }
    if (!fetch[n].isMusic) fetch[n].counter = (fetch[n].counter - 1) & 0x7FF;
    return out;
}

static void _DPCWrite(uint32_t a,uint8_t d) {
    if (a >= 0x1F00) { _BankWrite(a,d);return; }
    if (a < 0x1040 || a >= 0x1080) return;
    const int n = a & 7;
    _DPCMusic();
    switch ((a >> 3) & 7) {
        case 0: fetch[n].top = d;fetch[n].flag = 0;break;
        case 1: fetch[n].bottom = d;break;
        case 2: fetch[n].counter = (fetch[n].counter & 0x700) | (fetch[n].isMusic ? fetch[n].top : d);break;
        case 3:
            fetch[n].counter = ((d & 7) << 8) | (fetch[n].counter & 0xFF);
            if (n >= 5) fetch[n].isMusic = (d & 0x10) != 0;
            break;
        case 6: dpcRandom = 1;break;
    }
}
static void _DPC(void) {
    memset(fetch,0,sizeof(fetch));dpcRandom = 1;dpcAt = c65.cycle;dpcPart = 0;
    _Banks(0xFF8,2,0,1);
}
static void _DPCHide(void) { vcsRead[PAGE(0x1000)] = NULL; }
static int _DPCReadAll(uint32_t a) { const int d = _DPCRead(a);_DPCHide();return d; } // (A new bank puts its first page there.)
static void _DPCWriteAll(uint32_t a,uint8_t d) { _DPCWrite(a,d);_DPCHide(); }
static void _DPCStart(void) { _DPC();_DPCHide(); }

// *******************************************************************************************
//
//                                  Activision's two bank board (FE)
//
// *******************************************************************************************

//
//      It has no hot address. The game changes banks with JSR and RTS, whose return address goes through 0x01FE. What is on the bus in the cycle after
//      that is the high byte of where it goes to, and its bit 5 is the bank.
//
static bool isNext;
static void _FE(void) { isNext = false;vcsBank = 0; }
static int KEEPINRAM(_FEWatch)(uint32_t a,int written) {
    const int d = (written >= 0) ? written : (a & 0x1000) ? _Whole(a) : (a & 0x1280) == 0x80 ? vcsRAM[a & 0x7F] : c65.bus;
    if (isNext) vcsBank = (d & 0x20) ? 0 : 1;
    isNext = a == 0x01FE;
    return d;
}

// *******************************************************************************************
//
//                                      The Supercharger (AR)
//
// *******************************************************************************************

//
//      It has 6K of RAM, in 2K banks, and 2K of ROM, and loads games from a tape. Its files are what was on the tapes : 8448 bytes for each load,
//      with a header at the end. Its own ROM isn't here : when that would load something, it is put in the RAM at once.
//
//      Reading 0x10nn keeps nn. 5 different addresses after that, the byte is written wherever the bus is, if writing is on. Using 0x1FF8 makes it the
//      register that says which banks are where.
//
//      The ROM is only this : it clears the TIA, and jumps to where the load is started, in memory that it was put in with it.
//
#define LOAD_SIZE       (8448)
#define LOAD_HEADER     (8192)
#define AR_ROM          (3)
#define AR_GO           (0xF5)                                                      // In the RIOT's RAM
#define AR_NUMBER       (0xFA)                                                      // Where a game puts the number of the load that it wants
static const uint8_t arCode[] = {
    0xA2,0xFF,0x9A,0xD8,                                                            // ldx #$FF ; txs ; cld
    0xA9,0x00,0xA2,0x04,                                                            // lda #0 ; ldx #4
    0x95,0x00,0xE8,0xE0,0x2D,0xD0,0xF9,                                             // loop : sta 0,x ; inx ; cpx #$2D ; bne loop
    0xA0,0x00,0xA2,0x00,                                                            // ldy #0 ; ldx #0
    0x4C,AR_GO,0x00                                                                 // jmp $F5
};
static const uint8_t arBanks[8][2] = { { 2,AR_ROM },{ 0,AR_ROM },{ 2,0 },{ 0,2 },{ 2,AR_ROM },{ 1,AR_ROM },{ 2,1 },{ 1,2 } };
static uint8_t arConfig,arHeld;
static int arCount;                                                                 // Of addresses since the byte was kept, or -1
static uint32_t arLast;

static void _ARLoad(int number) {
    const int loads = cartridge.size / LOAD_SIZE;
    const uint8_t *from = cartridge.data;
    for (int i = 0;i < loads;i++) if (cartridge.data[i * LOAD_SIZE + LOAD_HEADER + 5] == number) { from = cartridge.data + i * LOAD_SIZE;break; }
    const uint8_t *header = from + LOAD_HEADER;
    if (cartridge.size < LOAD_SIZE) {                                               // With no header : it is all of one load, for a config of 0x1D
        static const uint8_t usual[] = { 0,0,0x1D,24,0,0 };
        memcpy(cartRAM,cartridge.data,cartridge.size);header = usual;
        vcsRAM[AR_GO + 7 - 0x80] = cartRAM[0x17FC];vcsRAM[AR_GO + 8 - 0x80] = cartRAM[0x17FD];
    } else {
        for (int i = 0;i < header[3] && i < 32;i++) {
            const int bank = header[0x10 + i] & 3,page = (header[0x10 + i] >> 2) & 7;
            if (bank < 3) memcpy(cartRAM + bank * 0x800 + page * 256,from + i * 256,256);
        }
        vcsRAM[AR_GO + 7 - 0x80] = header[0];vcsRAM[AR_GO + 8 - 0x80] = header[1];
    }
    const uint8_t go[7] = { 0xCD,header[2],0xF0,0xCD,0xF8,0xFF,0x4C };              // cmp $F0nn ; cmp $FFF8 ; jmp
    memcpy(vcsRAM + AR_GO - 0x80,go,sizeof(go));
    vcsRAM[0] = header[2];                                                          // (Some look there for it.)
}

static uint8_t _ARRom(uint32_t a) {
    a &= 0x7FF;
    if (a == 0) _ARLoad(vcsRAM[AR_NUMBER - 0x80]);
    if (a == 0x7FC || a == 0x7FE) return 0x00;
    if (a == 0x7FD || a == 0x7FF) return 0xF8;
    return (a < sizeof(arCode)) ? arCode[a] : 0xEA;
}

static void _AR(void) {
    arConfig = 0;arCount = -1;arLast = 0;vcsBank = 0;
}

static int KEEPINRAM(_ARWatch)(uint32_t a,int written) {
    if (a != arLast) { arLast = a;if (arCount >= 0 && ++arCount > 5) arCount = -1; }
    if (!(a & 0x1000)) return written;
    if (a == 0x1FF8) { arConfig = arHeld;arCount = -1;vcsBank = (arConfig >> 2) & 7; }
    const int bank = arBanks[(arConfig >> 2) & 7][(a >> 11) & 1];
    if (!(a & 0xF00) && (!(arConfig & 2) || arCount < 0)) { arHeld = a;arCount = 0; }
    else if (arCount == 5) {
        if ((arConfig & 2) && bank != AR_ROM) cartRAM[bank * 0x800 + (a & 0x7FF)] = arHeld;
        arCount = -1;
    }
    return (bank == AR_ROM) ? ((arConfig & 1) ? c65.bus : _ARRom(a)) : cartRAM[bank * 0x800 + (a & 0x7FF)];
}

// *******************************************************************************************
//
//                                          All of them
//
// *******************************************************************************************

const VCSBOARD vcsBoards[] = {
    { "4K",false,_Small,_PlainRead,NULL,NULL,NULL },
    { "CV",false,_CV,_Nothing,NULL,NULL,NULL },
    { "F8",false,_F8,_BankRead,_BankWrite,NULL,NULL },
    { "F8SC",false,_F8SC,_BankRead,_BankWrite,NULL,NULL },
    { "F6",false,_F6,_BankRead,_BankWrite,NULL,NULL },
    { "F6SC",false,_F6SC,_BankRead,_BankWrite,NULL,NULL },
    { "F4",false,_F4,_BankRead,_BankWrite,NULL,NULL },
    { "F4SC",false,_F4SC,_BankRead,_BankWrite,NULL,NULL },
    { "FA",false,_FA,_BankRead,_BankWrite,NULL,NULL },
    { "FA2",false,_FA2,_BankRead,_BankWrite,NULL,NULL },
    { "EF",false,_EF,_BankRead,_BankWrite,NULL,NULL },
    { "EFSC",false,_EFSC,_BankRead,_BankWrite,NULL,NULL },
    { "DF",false,_DF,_BankRead,_BankWrite,NULL,NULL },
    { "DFSC",false,_DFSC,_BankRead,_BankWrite,NULL,NULL },
    { "BF",false,_BF,_BankRead,_BankWrite,NULL,NULL },
    { "BFSC",false,_BFSC,_BankRead,_BankWrite,NULL,NULL },
    { "F0",false,_F0,_F0Read,_F0Write,NULL,NULL },
    { "E0",false,_E0,_E0Read,_E0Write,NULL,NULL },
    { "E7",false,_E7,_E7Read,_E7Write,NULL,NULL },
    { "3F",false,_3F,_Nothing,NULL,_3FLow,NULL },
    { "3E",false,_3F,_Nothing,NULL,_3ELow,NULL },
    { "UA",false,_UA,_Nothing,NULL,_UALow,NULL },
    { "0840",false,_UA,_Nothing,NULL,_0840Low,NULL },
    { "SB",false,_SB,_Nothing,NULL,_SBLow,NULL },
    { "X07",false,_UA,_Nothing,NULL,_X07Low,NULL },
    { "4K, many",false,_Pick,_Nothing,NULL,NULL,NULL },
    { "DPC",false,_DPCStart,_DPCReadAll,_DPCWriteAll,NULL,NULL },
    { "FE",true,_FE,_Nothing,NULL,NULL,_FEWatch },
    { "AR",true,_AR,_Nothing,NULL,NULL,_ARWatch },
    { NULL }
};

int VCSFindBoard(const char *name) {
    for (int i = 0;vcsBoards[i].name != NULL;i++) if (strcmp(vcsBoards[i].name,name) == 0) return i;
    return -1;
}
