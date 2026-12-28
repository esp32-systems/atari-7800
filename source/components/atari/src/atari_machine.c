// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      atari_machine.c
//      Purpose :   Which of the two it is, turning it on, and a frame
//      Date :      28th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      A 7800 is both. It looks at a cartridge when it is turned on, and if it isn't one of its own it is a 2600 until it is turned off. Here
//      vcs_machine.c is the 2600 and pro_machine.c the 7800, and only one is running.
//
//      Time is in the units of whichever it is : colour clocks for the 2600, and MARIA's clocks, half as long, for the 7800.
//

#include "atari_local.h"
#include "pokey_module.h"
#ifdef CPU_DEBUGGER
#include "c65_debugger.h"
#endif

#define NTSC_CLOCK      (3579545)                                                   // Colour clocks a second, of the TIA's 160 pixels
#define PAL_CLOCK       (3546894)
#define USUAL_FRAME     (262 * TIA_LINE)
#define MEASURE_FRAMES  (60)
#define MEASURE_FROM    (15)
#define PAL_LINES       (285)                                                       // More than this, and it is for PAL

static int kind = SYSTEM_2600,region = REGION_NTSC;
static int wantedRegion = REGIONS;
static bool isStartWanted = true,isSkipped = false,isToPower = false;
static const MACHINE *machine = &vcsMachine;
static bool isShown = false,isDone = false;
static int64_t clockAll = 0;                                                        // As 64 bits, at clockFrom
static uint32_t clockFrom = 0;
static uint32_t frameUnits = USUAL_FRAME;
static uint32_t soundAll = 0,soundFrom = 0;                                         // The sound's time, in colour clocks, when c65.cycle was soundFrom

int64_t KEEPINRAM(MCHClock)(void) { return clockAll + (uint32_t)(c65.cycle - clockFrom); }
int MCHRate(void) { return ((region == REGION_NTSC) ? NTSC_CLOCK : PAL_CLOCK) * ((kind == SYSTEM_7800) ? 2 : 1); }
int MCHFrameTime(void) { return (int)((int64_t)frameUnits * 1000000 / MCHRate()); }
int MCHSystem(void) { return kind; }
int MCHRegion(void) { return region; }
bool KEEPINRAM(MCHIsShown)(void) { return isShown; }
uint32_t KEEPINRAM(MCHSoundTime)(void) { return soundAll + ((kind == SYSTEM_7800) ? (c65.cycle - soundFrom) >> 1 : c65.cycle - soundFrom); }

const char *MCHName(void) {
    static const char *const names[SYSTEMS][REGIONS] = { { "2600, NTSC","2600, PAL","2600, SECAM" },{ "7800, NTSC","7800, PAL","7800, PAL" } };
    return names[kind][region];
}

void KEEPINRAM(MCHSetFrameLength)(uint32_t units,int lines) {
    MCHSTATISTICS *s = MCHGetStatistics();
    if (lines != s->lines) s->odd++;
    s->lines = lines;frameUnits = units;
    isDone = true;
    #ifdef CPU_DEBUGGER
    DBGNewFrame();
    #endif
}

/**
 * @brief      The 7800's ROM didn't like the cartridge. It is one that isn't signed, or a 2600's.
 */
void MCHBecome2600(void) { isSkipped = isToPower = true;C65Stop(); }

static void _Keep(void) {
    clockAll = MCHClock();clockFrom = c65.cycle;
    const uint32_t passed = (c65.cycle - soundFrom) & ~1u;
    soundAll += (kind == SYSTEM_7800) ? passed >> 1 : passed;soundFrom += passed;
    if ((int32_t)(c65.nmiAt - c65.cycle) > 0x20000000) c65.nmiAt = c65.cycle + C65_FAR; // Times that are far away mustn't be got to.
    if ((int32_t)(c65.irqAt - c65.cycle) > 0x20000000) c65.irqAt = c65.cycle + C65_FAR;
    if ((int32_t)(c65.dmaAt - c65.cycle) > 0x20000000) c65.dmaAt = c65.cycle + C65_FAR;
    machine->keep();
}

/**
 * @brief      A 2600's cartridge doesn't say what it is for, but it makes its own frames : run it for a second, and see how long they are.
 */
static void _Measure(void) {
    int count = 0;
    isShown = false;AUDMute(true);
    region = REGION_NTSC;
    machine->start();
    for (int i = 0;i < MEASURE_FRAMES;i++) {
        isDone = false;
        while (!isDone) C65Execute();
        _Keep();
        if (i >= MEASURE_FROM && MCHGetStatistics()->lines > PAL_LINES && MCHGetStatistics()->lines < 340) count++;
    }
    cartridge.region = (count > (MEASURE_FRAMES - MEASURE_FROM) / 2) ? REGION_PAL : REGION_NTSC;
    cartridge.isRegionKnown = true;
    AUDMute(false);
}

void MCHPower(void) {
    static uint32_t check = 0;
    _Keep();
    if (cartridge.check != check) { check = cartridge.check;isSkipped = false; }    // (Another one : ask the ROM again.)
    isToPower = false;
    if (!cartridge.isIn) {
        cartridge.system = SYSTEM_2600;cartridge.region = (wantedRegion != REGIONS) ? wantedRegion : REGION_NTSC;
        if (MCHGetStart() && PROHasGame(cartridge.region)) cartridge.system = SYSTEM_7800;
        else if (MCHGetStart() && wantedRegion == REGIONS && PROHasGame(REGION_PAL)) { cartridge.system = SYSTEM_7800;cartridge.region = REGION_PAL; }
    }
    kind = cartridge.system;
    machine = (kind == SYSTEM_7800) ? &proMachine : &vcsMachine;
    if (cartridge.isIn && kind == SYSTEM_2600 && !cartridge.isRegionKnown) _Measure();
    region = (wantedRegion != REGIONS) ? wantedRegion : cartridge.region;
    if (cartRAM != NULL) memset(cartRAM,0,CART_RAM);
    soundFrom = clockFrom = c65.cycle;
    AUDReset(MCHSoundTime());
    PADReset();
    VIDMakeColours();
    MCHGetStatistics()->lines = (region == REGION_PAL) ? 312 : 262;
    machine->start();
    MCHSetSpeed(MCHGetSpeed());                                                     // (Time may be in other units.)
    #ifdef CPU_DEBUGGER
    DBGNewFrame();DBGAfterReset();
    #endif
}

int MCHGetRegion(void) { return wantedRegion; }
void MCHSetRegion(int n) { if (n != wantedRegion) { wantedRegion = n;if (cartRAM != NULL) MCHPower(); } }
int MCHGetStart(void) { return isStartWanted && !isSkipped; }
void MCHSetStart(int on) { isStartWanted = on != 0; }

uint8_t MCHPeek(uint16_t address) { return machine->peek(address); }
void MCHPoke(uint16_t address,uint8_t data) { machine->poke(address,data); }
#ifdef CPU_DEBUGGER
static void _Lines(int n,char *buffer) { machine->lines(n,buffer); }
static uint8_t _Page(int page,uint16_t offset) { return cartridge.data[(page * 0x1000 + (offset & 0xFFF)) % cartridge.size]; }
#endif

bool MCHInitialise(void) {
    if (!CARInitialise() || !VIDInitialise() || !POKInitialise() || !VCSInitialise() || !PROInitialise()) return false;
    #ifdef CPU_DEBUGGER
    DBGSetMachine(MCHPeek,_Lines,MCHPower);
    DBGSetPages(_Page,1024,0);
    #endif
    MCHPower();
    return true;
}

void KEEPINRAM(MCHRunFrame)(bool draw) {
    isShown = draw;
    PADUpdate();
    if (cartridge.isIn || kind == SYSTEM_7800) {
        isDone = false;
        #ifdef CPU_DEBUGGER
        while (!isDone && !isToPower && DBGExecute()) { }
        #else
        while (!isDone && !isToPower) C65Execute();
        #endif
        if (isToPower) MCHPower();
    } else {
        c65.cycle += USUAL_FRAME;
        frameUnits = USUAL_FRAME;AUDAdvance(MCHSoundTime());
        for (int i = 0;i < MCH_ROWS && draw;i++) {                                  // Nothing
            MCHLINE *l = VIDNextLine();
            l->row = i;l->kind = SYSTEMS;l->crossX = l->crossY = -1;VIDLine();
        }
    }
    MCHGetStatistics()->cycles = MCHClock() / machine->step;
    _Keep();
}
