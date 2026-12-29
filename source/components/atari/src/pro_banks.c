// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      pro_banks.c
//      Purpose :   The boards in the 7800's cartridges
//      Date :      28th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      The header of a .a78 file says what is in it. The kinds are :
//
//          Linear          Up to 48K, against the top of memory
//          SuperGame       16K banks. The last is at C000, and writing to 8000-BFFF chooses the one at 8000. There may be RAM or ROM at 4000, or else it is the last but one
//          Activision      16K at A000, chosen by writing to FF80-FF87. The rest is 8K pieces of the last two banks
//          Absolute        16K at 4000, chosen by writing 1 or 2 to 8000, and 32K
//          Banksets        Two of either of the first two : MARIA reads the second one
//
//      POKEYs are at 440, 450, 800 or 4000.
//

#include "atari_local.h"
#include "pokey_module.h"

#define BANK            (0x4000)

int proChips = 0;
static int banks,selected,fixed;                                                    // 16K banks that can be chosen, which is, and how much ROM is before them
static int setSize;                                                                 // Where the second bankset is, or 0
static uint32_t noiseFrom[2];                                                       // When each POKEY's noise began

static void KEEPINRAM(_Show)(int address,int size,int offset) {
    const uint8_t *from = cartridge.data + offset;
    for (int i = 0;i < size / 256;i++) {
        proRead[(address >> 8) + i] = from + i * 256;
        marRead[(address >> 8) + i] = from + setSize + i * 256;
    }
}

static void KEEPINRAM(_Choose)(int bank) {
    selected = bank % banks;
    if (cartridge.board & PRO_ACTIVISION) _Show(0xA000,BANK,selected * BANK);
    else if (cartridge.board & PRO_ABSOLUTE) _Show(0x4000,BANK,selected * BANK);
    else _Show(0x8000,BANK,fixed + selected * BANK);
}

void PBKReset(void) { selected = 0;noiseFrom[0] = noiseFrom[1] = c65.cycle; }

/**
 * @brief      What is where. The bank stays as it is : the console's own latch, which this is also for, isn't connected to the cartridge's. Ninja
 *             Golf writes to it from a bank that it has chosen.
 */
void PBKMap(void) {
    const int board = cartridge.board;
    for (int p = 0x40;p < 256;p++) { proRead[p] = marRead[p] = NULL;proWrite[p] = NULL; }
    proChips = ((board & (PRO_POKEY_4000 | PRO_POKEY_450 | PRO_POKEY_800)) ? 1 : 0) | ((board & PRO_POKEY_440) ? 2 : 0);
    if (!cartridge.isIn || cartridge.system != SYSTEM_7800) return;
    setSize = (board & PRO_BANKSETS) ? cartridge.size / 2 : 0;
    const int size = (setSize != 0) ? setSize : cartridge.size;
    fixed = 0;banks = size / BANK;
    if (banks < 1) banks = 1;
    if (board & PRO_ACTIVISION) {
        const int last = size - 2 * BANK;                                           // Its last 32K
        _Show(0x4000,0x2000,last + 0x2000);_Show(0x6000,0x2000,last);
        _Show(0x8000,0x2000,last + 0x6000);_Show(0xE000,0x2000,last + 0x4000);
        _Choose(selected);
    } else if (board & PRO_ABSOLUTE) { banks = 2;_Show(0x8000,2 * BANK,size - 2 * BANK);_Choose(selected); }
    else if (board & PRO_SUPERGAME) {
        if ((board & PRO_ROM_4000) || (size % (8 * BANK) == BANK && size > 8 * BANK)) { fixed = BANK;banks--;_Show(0x4000,BANK,0); }
        else if (size >= 2 * BANK) _Show(0x4000,BANK,size - 2 * BANK);              // (Whether the header says so or not)
        _Show(0xC000,BANK,size - BANK);
        _Choose(selected);
    } else {
        const int start = (size >= 0xC000) ? 0x4000 : (0x10000 - size) & 0xFF00;
        _Show(start,0x10000 - start,(size >= 0xC000) ? size - 0xC000 : 0);
    }
    if (board & (PRO_RAM_4000 | PRO_MIRROR_RAM | PRO_HALT_RAM | PRO_BANKED_RAM)) for (int p = 0;p < 64;p++) {
        uint8_t *at = cartRAM + ((board & PRO_MIRROR_RAM) ? p & ~1 : p) * 256;
        proRead[0x40 + p] = proWrite[0x40 + p] = at;
        marRead[0x40 + p] = (board & PRO_HALT_RAM) ? at + BANK : at;                // (MARIA has 16K of its own, which is written at C000)
        if (board & PRO_HALT_RAM) proWrite[0xC0 + p] = at + BANK;
    }
}

/**
 * @brief      Which POKEY an address is, 0 or 1, or -1
 */
static int KEEPINRAM(_Pokey)(uint32_t a) {
    const int board = cartridge.board;
    if ((board & PRO_POKEY_450) && a >= 0x450 && a < 0x460) return 0;
    if ((board & PRO_POKEY_440) && a >= 0x440 && a < 0x450) return 1;
    if ((board & PRO_POKEY_800) && a >= 0x800 && a < 0x810) return 0;
    if ((board & PRO_POKEY_4000) && a >= 0x4000 && a < 0x8000) return 0;
    return -1;
}

int KEEPINRAM(PBKRead)(uint32_t a) {
    const int n = _Pokey(a);
    if (n < 0) return -1;
    return ((a & 15) == POK_RANDOM) ? POKNoise((c65.cycle - noiseFrom[n]) / 4,false) : 0xFF;
}

void KEEPINRAM(PBKWrite)(uint32_t a,uint8_t d) {
    const int n = _Pokey(a);
    if (n >= 0) {
        if ((a & 15) == POK_SKCTL && (d & 3) == 0) noiseFrom[n] = c65.cycle;
        AUDWrite((n == 0 ? AUD_POKEY1 : AUD_POKEY2) + (a & 15),d,MCHSoundTime());
        return;
    }
    if (cartridge.board & PRO_ACTIVISION) { if (a >= 0xFF80 && a < 0xFF88) _Choose(a & 7); }
    else if (cartridge.board & PRO_ABSOLUTE) { if (a == 0x8000 && (d == 1 || d == 2)) _Choose(d - 1); }
    else if ((cartridge.board & PRO_SUPERGAME) && a >= 0x8000 && a < 0xC000) _Choose(d);
}

void PBKLines(int n,char *buffer) {
    if (n == 0) sprintf(buffer,"BNK\t%d\tTYP\t%04X",selected,cartridge.board);
}
