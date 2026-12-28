// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      vcs_watched.c
//      Purpose :   The 2600's processor, for a cartridge that must see every cycle
//      Date :      28th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Most boards only want to know about some addresses, and the rest is read quickly. The Supercharger counts what is on the address bus, and
//      Activision's FE board looks at what comes after a push. For those there is this copy of the processor, in
//      which each cycle goes to the board first.
//

#include "atari_local.h"

#define CYCLE           (3)
void VCSEvent(void);                                                                // In vcs_machine.c
void VCSStop(uint32_t address);

static uint8_t _Read(uint32_t address) {
    const uint32_t a = address & 0x1FFF;
    const int d = vcsBoard->watch(a,-1);
    if (a & 0x1000) return (d < 0) ? c65.bus : d;
    return VCSSlowRead(address);
}
static void _Write(uint32_t address,uint8_t d) { vcsBoard->watch(address & 0x1FFF,d);if (!(address & 0x1000)) VCSSlowWrite(address,d); }

#define C65_KEEP(x)             x                                                   // (Few games need it, and there isn't room for them all.)
#define C65_RUN                 VCSWatchedRun
#define C65_RESET               VCSWatchedReset
#define C65_STEP                CYCLE
#define C65_ZERO(a)             ((uint8_t *)NULL)
#define C65_PAGE_READ(a)        ((const uint8_t *)NULL)
#define C65_PAGE_WRITE(a)       ((uint8_t *)NULL)
#define C65_SLOW_READ(a)        _Read(a)
#define C65_SLOW_WRITE(a,d)     _Write(a,d)
#define C65_DMA(a)              VCSStop(a)
#define C65_HALT_WRITES         (0)
#define C65_EVENT()             VCSEvent()
#include "c65_execute.h"
