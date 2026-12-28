// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      vcs_machine.c
//      Purpose :   The 2600 : its memory, its time, and its frames
//      Date :      28th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      The time is c65.cycle, in colour clocks : a cycle of the processor is 3. The TIA is brought up to date when it is used.
//
//      The processor has 13 address lines. A12 is the cartridge. Without it A7 is the RIOT, and not A7 the TIA. A9 is the RIOT's ports and
//      timer, and not A9 its RAM, which is seen in pages 0 and 1.
//
//      WSYNC stops the processor at its next read, until the line ends.
//
//      A frame is from the end of a VSYNC to the next, so it is as long as the program makes it. If there isn't one, it is ended anyway.
//

#include "atari_local.h"
#ifdef CPU_DEBUGGER
#include "c65_debugger.h"
#endif

#define CYCLE           (3)
#define MOST_LINES      (380)                                                       // With no VSYNC
#define FEWEST_LINES    (120)                                                       // A VSYNC sooner than this isn't one.
#define SOUND_LINES     (64)                                                        // How often the sound is told the time

const uint8_t *vcsRead[32];
uint8_t *vcsWrite[32];
uint8_t vcsRAM[128];
const VCSBOARD *vcsBoard = &vcsBoards[0];
int vcsBank = 0;

static RIOT riot;
static TIALINE spare;
static uint32_t frameAt;                                                            // When the last frame ended
static int lines = 0;                                                               // Since then
static bool isFrameDone;
static uint32_t waitTo;                                                             // When WSYNC lets the processor go on

#define COUNT_TO_X(c)   ((TIA_WIDTH - (c)) % TIA_WIDTH)                             // Where an object is in the line, nearly

// *******************************************************************************************
//
//                                         The picture
//
// *******************************************************************************************

/**
 * @brief      The first line shown, after VSYNC. The usual picture is 192 of 262 lines from the 37th, or 228 of 312 from the 45th.
 */
static inline int _FirstRow(void) { return (MCHGetStatistics()->lines > 285) ? 40 : 14; }

TIALINE *KEEPINRAM(TIANextLine)(void) { return &spare; }

static void KEEPINRAM(_EndFrame)(uint32_t now) {
    if (isFrameDone) return;
    if (MCHIsShown()) for (int row = lines - _FirstRow();row < MCH_ROWS;row++) {    // What is left is black.
        if (row < 0) continue;
        MCHLINE *l = VIDNextLine();
        l->row = row;l->kind = SYSTEMS;l->crossX = l->crossY = -1;
        VIDLine();
    }
    MCHSetFrameLength(now - frameAt,lines);
    frameAt = now;lines = 0;
    isFrameDone = true;
    C65Stop();
}

void KEEPINRAM(TIAShowLine)(int row) {
    const int y = lines - _FirstRow();
    if (y >= 0 && y < MCH_ROWS && MCHIsShown() && !isFrameDone) {
        MCHLINE *l = VIDNextLine();
        l->row = y;l->kind = SYSTEM_2600;
        PADCross(&l->crossX,&l->crossY);
        if (l->crossX < 0 || y < l->crossY - 5 || y > l->crossY + 5) l->crossX = l->crossY = -1; // (So that only those rows are drawn again.)
        memcpy(&l->tia,&spare,TIA_LINE_SIZE(&spare));
        VIDLine();
    }
    if (++lines >= MOST_LINES) _EndFrame(tia.lineAt + TIA_LINE);
}

void KEEPINRAM(TIASync)(bool isOn,uint32_t now) {
    if (isOn || lines < FEWEST_LINES) return;
    _EndFrame(tia.lineAt);
    tia.row = 0;
}

void KEEPINRAM(TIASoundWrite)(int reg,uint8_t d,uint32_t now) { AUDWrite(reg,d,now); }

static void KEEPINRAM(_Plan)(void) { c65.eventAt = tia.lineAt + SOUND_LINES * TIA_LINE;C65Refresh(); }

static void KEEPINRAM(_Event)(void) { TIARun(c65.cycle);AUDAdvance(c65.cycle);_Plan(); }

// *******************************************************************************************
//
//                                    What isn't plain memory
//
// *******************************************************************************************

/**
 * @brief      WSYNC, and a read has come. It goes on in the first cycle of the next line.
 */
static void KEEPINRAM(_Wait)(uint32_t address) {
    c65.dmaAt = c65.cycle + C65_FAR;C65Refresh();
    while (!PASSED(c65.cycle,waitTo)) c65.cycle += CYCLE;
}

/**
 * @brief      The light gun, which is a stick whose button is light. It sees it for a few lines, where it points, and a little late. (These are
 *             what makes Shooting Arcade's squares be where the cross is.)
 */
#define GUN_LATE        (21)
#define GUN_WIDTH       (20)

static bool _IsLit(uint32_t now) {
    int16_t x,y;
    PADCross(&x,&y);
    if (x < 0) return false;
    int row = lines - _FirstRow(),at = (int)(now - tia.lineAt) - TIA_BLANK;
    if (at < x / 2 + GUN_LATE + GUN_WIDTH - TIA_LINE) { at += TIA_LINE;row--; }
    return row >= y - 6 && row <= y + 6 && at >= x / 2 + GUN_LATE && at < x / 2 + GUN_LATE + GUN_WIDTH;
}

static uint8_t KEEPINRAM(_ReadTIA)(int reg,uint32_t now) {
    TIARun(now);
    uint8_t d = c65.bus & 0x3F;                                                     // Only two bits are ever driven.
    if (reg < 8) return d | TIACollisions(reg,now);
    if (reg < 12) return d | (PADPot(reg - 8,now - tia.dumpAt,tia.isDumped,riot.out[0] | ~riot.direction[0]) ? 0x80 : 0);
    if (reg < 14) {
        const bool isPressed = (PADPort(reg - 12) == PORT_GUN) ? _IsLit(now) : PADFire(reg - 12,riot.out[0] | ~riot.direction[0]);
        return d | (TIAButton(reg - 12,isPressed) ? 0x80 : 0);
    }
    return d;
}

uint8_t KEEPINRAM(VCSSlowRead)(uint32_t address) {
    const uint32_t a = address & 0x1FFF;
    if (a & 0x1000) { const int d = vcsBoard->read(a);return (d < 0) ? c65.bus : d; }
    uint8_t d;
    if (!(a & 0x80)) d = _ReadTIA(a & 15,c65.cycle + CYCLE);
    else if (!(a & 0x200)) d = vcsRAM[a & 0x7F];
    else {
        const uint8_t in[2] = { PADDirections(),PADSwitches() };
        d = RIORead(&riot,a & 0x1F,c65.cycle,in);
    }
    if (vcsBoard->low != NULL) vcsBoard->low(a,-1);
    return d;
}

void KEEPINRAM(VCSSlowWrite)(uint32_t address,uint8_t d) {
    const uint32_t a = address & 0x1FFF;
    if (a & 0x1000) { if (vcsBoard->write != NULL) vcsBoard->write(a,d);return; }
    if (!(a & 0x80)) {
        if ((a & 0x3F) == WSYNC) { TIARun(c65.cycle);waitTo = tia.lineAt + TIA_LINE;c65.dmaAt = c65.cycle;C65Refresh(); } // (In a line's last cycle, it is in time for that line.)
        else TIAWrite(a & 0x3F,d,c65.cycle + CYCLE);
    } else if (!(a & 0x200)) vcsRAM[a & 0x7F] = d;
    else RIOWrite(&riot,a & 0x1F,d,c65.cycle);
    if (vcsBoard->low != NULL) vcsBoard->low(a,d);
}

#define C65_RUN                 VCSRun
#define C65_RESET               _Reset
#define C65_STEP                CYCLE
#define C65_ZERO(a)             (((a) & 0x80) ? &vcsRAM[(a) & 0x7F] : NULL)
#define C65_PAGE_READ(a)        vcsRead[((a) >> 8) & 0x1F]
#define C65_PAGE_WRITE(a)       vcsWrite[((a) >> 8) & 0x1F]
#define C65_SLOW_READ(a)        VCSSlowRead(a)
#define C65_SLOW_WRITE(a,d)     VCSSlowWrite(a,d)
#define C65_DMA(a)              _Wait(a)
#define C65_HALT_WRITES         (0)
#define C65_EVENT()             _Event()
static void _Reset(bool isPower);
void VCSRun(void);
#include "c65_execute.h"

void KEEPINRAM(VCSEvent)(void) { _Event(); }
void KEEPINRAM(VCSStop)(uint32_t address) { _Wait(address); }

// *******************************************************************************************
//
//                                         The machine
//
// *******************************************************************************************

static uint8_t _Peek(uint16_t address) {
    const uint32_t a = address & 0x1FFF;
    if ((a & 0x1280) == 0x80) return vcsRAM[a & 0x7F];
    if (a & 0x1000) {
        const uint8_t *p = vcsRead[a >> 8];
        if (p != NULL) return p[a & 0xFF];
        return (vcsBank * 0x1000 + (a & 0xFFF) < cartridge.size) ? cartridge.data[vcsBank * 0x1000 + (a & 0xFFF)] : 0; // (Which may not be so, for some boards)
    }
    if (!(a & 0x80)) return ((a & 15) < 8) ? ((tia.hits >> ((a & 7) == 7 ? 13 : (a & 7) * 2)) & 1) << 7 : 0;
    if ((a & 0x17) == 0x14 || (a & 7) == 4) return RIOTimer(&riot,c65.cycle);
    return ((a & 7) == 0) ? PADDirections() : ((a & 7) == 2) ? PADSwitches() : 0;
}

static void _Poke(uint16_t address,uint8_t d) {
    const uint32_t a = address & 0x1FFF;
    if ((a & 0x1280) == 0x80) vcsRAM[a & 0x7F] = d;
    else if ((a & 0x1000) && vcsRead[a >> 8] != NULL) ((uint8_t *)vcsRead[a >> 8])[a & 0xFF] = d;
    else if ((a & 0x1080) == 0) TIAWrite(a & 0x3F,d,c65.cycle);
}

static void _Lines(int n,char *buffer) {
    TIAOBJECT *o = tia.objects;
    if (n == 0) sprintf(buffer,"LN\t%d\tCL\t%d",lines,(int)(c65.cycle - tia.lineAt));
    if (n == 1) sprintf(buffer,"P\t%d %d",(COUNT_TO_X(o[0].counter)),(COUNT_TO_X(o[1].counter)));
    if (n == 2) sprintf(buffer,"M\t%d %d",(COUNT_TO_X(o[2].counter)),(COUNT_TO_X(o[3].counter)));
    if (n == 3) sprintf(buffer,"TIM\t%02X",RIOTimer(&riot,c65.cycle));
    if (n == 4) sprintf(buffer,"BNK\t%d\t%s",vcsBank,vcsBoard->name);
}

static void _Start(void) {
    memset(vcsRAM,0,sizeof(vcsRAM));
    memset(&spare,0,sizeof(spare));
    c65.step = CYCLE;
    vcsBoard = &vcsBoards[cartridge.board];
    for (int i = 0;i < 32;i++) { vcsRead[i] = NULL;vcsWrite[i] = NULL; }
    vcsBank = 0;lines = 0;frameAt = c65.cycle;
    c65.nmiAt = c65.irqAt = c65.cycle + C65_FAR;
    RIOReset(&riot,c65.cycle,CYCLE);
    TIAReset(c65.cycle);
    AUDWrite(AUD_CHIPS,0,c65.cycle);
    if (vcsBoard->reset != NULL) vcsBoard->reset();
    c65.run = vcsBoard->isWatched ? VCSWatchedRun : VCSRun;
    if (vcsBoard->isWatched) VCSWatchedReset(true); else _Reset(true);
    c65.dmaAt = c65.cycle + C65_FAR;
    _Plan();
}

static void _Keep(void) {
    isFrameDone = false;
    RIOKeep(&riot,c65.cycle);
    if (c65.cycle - tia.dumpAt > 0x20000000) tia.dumpAt = c65.cycle - 0x20000000;
    if (c65.cycle - tia.moveAt > 0x20000000) tia.moveAt += (c65.cycle - tia.moveAt) & ~63u;
}

const MACHINE vcsMachine = { _Start,_Peek,_Poke,_Lines,_Keep,CYCLE };
bool VCSInitialise(void) { return true; }
