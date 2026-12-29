// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      pro_machine.c
//      Purpose :   The 7800 : its memory, its time, and its frames
//      Date :      28th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      The time is c65.cycle, in MARIA's clocks, 7.16MHz. A cycle of the processor (SALLY) is 4, or 6 when it uses the TIA or the RIOT. A line is 454.
//
//      MARIA stops the processor from the 28th clock of each line that has a picture, for as long as it takes to read what is in it. That is shown in
//      the next line. A frame is 263 lines, or 313 for PAL, and all but 20 of them have a picture.
//
//      Its memory :
//
//          0000    The TIA. Until it is locked, a register that chooses what is on the bus (INPTCTRL)
//          0020    MARIA
//          0040    RAM. (It is the same as at 2040, and page 1 as page 21, but the first 64 bytes are the chips again)
//          0280    The RIOT's ports and timer. 0480, its RAM
//          1800    RAM, 4K
//          4000    The cartridge
//

#include "atari_local.h"
#include "pokey_module.h"
#ifdef CPU_DEBUGGER
#include "c65_debugger.h"
#endif

#define CYCLE           (4)
#define SLOW            (2)                                                         // More, for the TIA and the RIOT
#define DARK_LINES      (20)
#define SOUND_LINES     (64)
#define NTSC_LINES      (263)
#define PAL_LINES       (313)

enum { INPT_LOCK = 1,INPT_MARIA = 2,INPT_CART = 4,INPT_TIA = 8 };

const uint8_t *proRead[256];
uint8_t *proWrite[256];
const uint8_t *marRead[256];
bool proHasROM = false;

static uint8_t *ram;                                                                // 4K, from 0x1800
static uint8_t riotRAM[128];
static RIOT riot;
static uint32_t lineAt;
static int line,lines = NTSC_LINES;
static int firstRow = 1;                                                            // The line that is the first shown
static bool isBuilt;                                                                // This line's DMA has been done, or there is none
static bool isShowing;                                                              // It has something for the next line
static bool isWaiting;                                                              // WSYNC
static uint32_t waitTo;
static bool isFrameDone;
static uint8_t inptctrl;
static uint8_t *rom = NULL;                                                         // Its own
static int romSize = 0;
static uint32_t dumpAt;
static bool isDumped;
static uint8_t vblank;                                                              // As the TIA has it, for the pots

// *******************************************************************************************
//
//                                        Lines, and DMA
//
// *******************************************************************************************

#define IS_ON()         ((maria.reg[MAR_CTRL] & 0x60) == 0x40)

static inline bool _HasDMA(void) { return line < lines - DARK_LINES; }
static inline bool _IsBlank(void) { return line >= lines - DARK_LINES - 2 && line < lines - 1; } // (MSTAT. It is a line or two ahead of the DMA.)

/**
 * @brief      This line's DMA.
 *
 * @param[in]  from  When it can start
 *
 * @return     How long it stops the processor for
 */
static int KEEPINRAM(_BuildLine)(uint32_t from) {
    isBuilt = true;isShowing = false;
    if (!_HasDMA() || !IS_ON()) return 0;
    bool isInterrupt;
    const int time = MARBuild(&isInterrupt);
    isShowing = true;
    if (line == lines - DARK_LINES - 1) isInterrupt = false;                        // (No zone follows the last line : what is after the list isn't one.)
    if (isInterrupt) { c65.nmiAt = from + time;C65Refresh(); }
    return time;
}

static void KEEPINRAM(_ShowLine)(void) {
    const int row = line - firstRow;
    if (!MCHIsShown() || row < 0 || row >= MCH_ROWS) return;
    MCHLINE *l = VIDNextLine();
    l->row = row;l->kind = SYSTEM_7800;
    PADCross(&l->crossX,&l->crossY);
    if (l->crossX < 0 || row < l->crossY - 5 || row > l->crossY + 5) l->crossX = l->crossY = -1;
    memcpy(&l->maria,&maria.line,MAR_LINE_SIZE(&maria.line));
    VIDLine();
}

static void KEEPINRAM(_LinesTo)(uint32_t now) {
    while (PASSED(now,lineAt + MAR_LINE)) {
        if (!isBuilt) _BuildLine(lineAt + MAR_DMA_AT);                              // (Only if the processor has stopped)
        _ShowLine();
        lineAt += MAR_LINE;
        MARStartLine(isShowing);
        isBuilt = isShowing = false;
        if (++line < lines) continue;
        line = 0;
        MARStartFrame();
        MCHSetFrameLength(lines * MAR_LINE,lines);
        isFrameDone = true;
        C65Stop();
    }
}

static inline void _NextStop(void) {
    c65.dmaAt = isWaiting ? c65.cycle : (!isBuilt && _HasDMA()) ? lineAt + MAR_DMA_AT : lineAt + MAR_LINE + ((_HasDMA() || line == lines - 1) ? MAR_DMA_AT : 0);
}

/**
 * @brief      The processor has to wait here : for DMA, or for the line to end, or neither, as a line without DMA began.
 */
static void KEEPINRAM(_Stop)(uint32_t address) {
    _LinesTo(c65.cycle);
    if (!isBuilt && PASSED(c65.cycle,lineAt + MAR_DMA_AT)) {
        const int time = _BuildLine(c65.cycle);
        c65.cycle += (time + CYCLE - 1) & ~(CYCLE - 1);
    }
    if (isWaiting) {
        isWaiting = false;
        if (!isBuilt && !PASSED(lineAt + MAR_DMA_AT,waitTo)) _BuildLine(lineAt + MAR_DMA_AT);
        while (!PASSED(c65.cycle,waitTo)) c65.cycle += CYCLE;
        _LinesTo(c65.cycle);
    }
    _NextStop();
    C65Refresh();
}

static void KEEPINRAM(_Plan)(void) { c65.eventAt = lineAt + SOUND_LINES * MAR_LINE;C65Refresh(); }
static void KEEPINRAM(_Event)(void) { _LinesTo(c65.cycle);_NextStop();AUDAdvance(MCHSoundTime());_Plan(); }

// *******************************************************************************************
//
//                                         The registers
//
// *******************************************************************************************

/**
 * @brief      The top of memory is the console's own ROM, or the cartridge.
 */
static void _MapROM(void) {
    PBKMap();
    if (!(inptctrl & INPT_CART) && rom != NULL)
        for (int p = 256 - romSize / 256;p < 256;p++) { proRead[p] = marRead[p] = rom + (p - (256 - romSize / 256)) * 256;proWrite[p] = NULL; }
}

static bool _IsTwoButton(int port) { const uint8_t bit = (port == 0) ? 4 : 16;return (riot.direction[1] & bit) && !(riot.out[1] & bit); }

/**
 * @brief      The light gun sees a patch of the picture around where it points, a little late. The games allow for both : these are what makes
 *             Crossbow's mark, and Barnyard Blaster's bottles, be where the cross is.
 */
#define GUN_LATE        (60)
#define GUN_WIDTH       (40)
#define GUN_LINES       (15)                                                        // Above and below

static bool _IsLit(void) {
    int16_t x,y;
    PADCross(&x,&y);
    if (x < 0) return false;
    int row = line - firstRow,at = (int)(c65.cycle - lineAt) - MAR_PICTURE_AT;
    if (at < x + GUN_LATE + GUN_WIDTH - MAR_LINE) { at += MAR_LINE;row--; }         // It is so late that it is in the next line.
    return row >= y - GUN_LINES && row <= y + GUN_LINES && at >= x + GUN_LATE && at < x + GUN_LATE + GUN_WIDTH;
}

static uint8_t KEEPINRAM(_ReadTIA)(int reg) {
    uint8_t d = c65.bus & 0x3F;
    if (reg >= 8 && reg < 12) return d | (PADPot(reg - 8,(c65.cycle - dumpAt) / 2,isDumped,riot.out[0] | ~riot.direction[0]) ? 0x80 : 0);
    if (reg == 12 || reg == 13) {
        const int port = reg - 12;
        if (PADPort(port) == PORT_GUN) return d | (_IsLit() ? 0 : 0x80);
        return d | ((PADFire(port,riot.out[0] | ~riot.direction[0]) && !_IsTwoButton(port)) ? 0 : 0x80);
    }
    return d;
}

static void KEEPINRAM(_WriteLow)(uint32_t reg,uint8_t d) {
    if (!(inptctrl & INPT_LOCK)) {
        inptctrl = d;
        if ((d & (INPT_LOCK | INPT_TIA)) == (INPT_LOCK | INPT_TIA)) { MCHBecome2600();return; }
        _MapROM();
        return;
    }
    if (reg >= AUDC0 && reg <= AUDV1) AUDWrite(reg,d,MCHSoundTime());
    if (reg == VBLANK) {
        if (d & 0x80) isDumped = true; else if (isDumped) { isDumped = false;dumpAt = c65.cycle; }
    }
}

static uint8_t KEEPINRAM(_SlowRead)(uint32_t a) {
    if (a >= 0x1000 || (a >= 0x400 && !(a >= 0x480 && a < 0x500))) { const int d = PBKRead(a);return (d < 0) ? c65.bus : d; }
    if (a >= 0x480) { c65.cycle += SLOW;return riotRAM[a & 0x7F]; }
    if (a >= 0x280 && a < 0x300) {
        c65.cycle += SLOW;
        const uint8_t in[2] = { PADDirections(),PADSwitches() };
        return RIORead(&riot,a & 0x1F,c65.cycle,in);
    }
    if (a & 0xC0) return ram[0x800 + (a & 0x1FF)];
    a &= 0xFF;
    if (a < 0x20) { c65.cycle += SLOW;return _ReadTIA(a & 15); }
    if (a == MAR_MSTAT) { _LinesTo(c65.cycle);return _IsBlank() ? 0x80 : 0; }
    return c65.bus;
}

static void KEEPINRAM(_SlowWrite)(uint32_t a,uint8_t d) {
    if (a >= 0x1000 || (a >= 0x400 && !(a >= 0x480 && a < 0x500))) { PBKWrite(a,d);return; }
    if (a >= 0x480) { c65.cycle += SLOW;riotRAM[a & 0x7F] = d;return; }
    if (a >= 0x280 && a < 0x300) { c65.cycle += SLOW;RIOWrite(&riot,a & 0x1F,d,c65.cycle);return; }
    if (a & 0xC0) { ram[0x800 + (a & 0x1FF)] = d;return; }
    a &= 0xFF;
    if (a < 0x20) { c65.cycle += SLOW;_WriteLow(a,d);return; }
    _LinesTo(c65.cycle);
    if (a == MAR_WSYNC) { isWaiting = true;waitTo = lineAt + MAR_LINE;c65.dmaAt = c65.cycle;C65Refresh();return; }
    _LinesTo(c65.cycle + CYCLE);
    MARWrite(a,d,(int)(c65.cycle + CYCLE - lineAt));
}

#define C65_RUN                 PRORun
#define C65_RESET               _Reset
#define C65_STEP                CYCLE
#define C65_ZERO(a)             (((a) & 0xC0) ? &ram[0x800 + (a)] : NULL)
#define C65_PAGE_READ(a)        proRead[(a) >> 8]
#define C65_PAGE_WRITE(a)       proWrite[(a) >> 8]
#define C65_SLOW_READ(a)        _SlowRead(a)
#define C65_SLOW_WRITE(a,d)     _SlowWrite(a,d)
#define C65_DMA(a)              _Stop(a)
#define C65_HALT_WRITES         (!isWaiting)
#define C65_EVENT()             _Event()
static void _Reset(bool isPower);
void PRORun(void);
#include "c65_execute.h"

// *******************************************************************************************
//
//                                         The machine
//
// *******************************************************************************************

static uint8_t _Peek(uint16_t a) {
    if (a < 0x200 && (a & 0xC0)) return ram[0x800 + a];
    const uint8_t *p = proRead[a >> 8];
    if (p != NULL) return p[a & 0xFF];
    if (a >= 0x480 && a < 0x500) return riotRAM[a & 0x7F];
    if ((a & 0xFF) >= 0x20 && a < 0x40) return (a == MAR_MSTAT) ? (_IsBlank() ? 0x80 : 0) : maria.reg[a];
    if (a == 0x280) return PADDirections();
    if (a == 0x282) return PADSwitches();
    if (a == 0x284) return RIOTimer(&riot,c65.cycle);
    return 0;
}

static void _Poke(uint16_t a,uint8_t d) {
    uint8_t *p = (a < 0x200 && (a & 0xC0)) ? &ram[0x800 + (a & 0x100)] : (uint8_t *)proRead[a >> 8];
    if (p != NULL) p[a & 0xFF] = d; else if (a >= 0x20 && a < 0x40) MARWrite(a,d,0);
}

static void _Lines(int n,char *buffer) {
    if (n == 0) sprintf(buffer,"LN\t%d\tCL\t%d",line,(int)(c65.cycle - lineAt));
    if (n == 1) sprintf(buffer,"DLL\t%04X",maria.list);
    if (n == 2) sprintf(buffer,"DL\t%04X",maria.objects);
    if (n == 3) sprintf(buffer,"OF\t%d",maria.offset);
    if (n == 4) sprintf(buffer,"CTL\t%02X\tCHB\t%02X",maria.reg[MAR_CTRL],maria.reg[MAR_CHBASE]);
    if (n > 4) PBKLines(n - 5,buffer);
}

static void _ReadROM(int region) {
    static const char *const ntsc[] = { "7800.u7","c300558-001a.u7","7800 BIOS (U).rom",NULL },*const pal[] = { "c300558-001b.u7","7800 BIOS (E).rom",NULL };
    if (rom != NULL) free(rom);
    rom = CARReadROM(region == REGION_PAL ? pal : ntsc + !cartridge.isIn,&romSize); // (The first has no game in it.)
    if (rom != NULL && romSize != 0x1000 && romSize != 0x4000) { free(rom);rom = NULL; }
    proHasROM = rom != NULL;
}

/**
 * @brief      Some consoles have a game of their own, for when there is no cartridge.
 */
bool PROHasGame(int region) { _ReadROM(region);return rom != NULL && romSize == 0x4000; }

static void _Start(void) {
    c65.step = CYCLE;
    memset(ram,0,0x1000);memset(riotRAM,0,sizeof(riotRAM));
    lines = (MCHRegion() == REGION_NTSC) ? NTSC_LINES : PAL_LINES;
    firstRow = 1 + (lines - DARK_LINES - MCH_ROWS) / 2;
    for (int i = 0;i < 256;i++) { proRead[i] = marRead[i] = NULL;proWrite[i] = NULL; }
    for (int i = 0;i < 16;i++) marRead[0x18 + i] = proRead[0x18 + i] = proWrite[0x18 + i] = ram + i * 256; // (Some say that it is at 0x2800 again. Robbo writes there, and stops if it is.)
    marRead[0] = ram + 0x800;marRead[1] = ram + 0x900;                              // (MARIA sees RAM there.)
    if (MCHGetStart()) _ReadROM(MCHRegion()); else { free(rom);rom = NULL; }
    inptctrl = (rom != NULL) ? 0 : INPT_LOCK | INPT_MARIA | INPT_CART;
    PBKReset();_MapROM();
    c65.nmiAt = c65.irqAt = c65.cycle + C65_FAR;
    RIOReset(&riot,c65.cycle,CYCLE);
    MARReset();
    lineAt = dumpAt = c65.cycle;line = 0;isBuilt = isShowing = isWaiting = isDumped = false;
    MARStartFrame();MARStartLine(false);
    AUDWrite(AUD_CHIPS,proChips,MCHSoundTime());
    c65.run = PRORun;
    _Reset(true);
    _NextStop();
    _Plan();
}

static void _Keep(void) {
    isFrameDone = false;
    RIOKeep(&riot,c65.cycle);
    if (c65.cycle - dumpAt > 0x20000000) dumpAt = c65.cycle - 0x20000000;
}

const MACHINE proMachine = { _Start,_Peek,_Poke,_Lines,_Keep,CYCLE };

bool PROInitialise(void) {
    #ifdef RUNTIME
    ram = malloc(0x1000);
    #else
    ram = heap_caps_malloc(0x1000,MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL);
    #endif
    return ram != NULL;
}
