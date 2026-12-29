// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      atari_local.h
//      Purpose :   What the machine's own files share
//      Date :      28th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once

#include <stdio.h>
#include <stdlib.h>
#include <stddef.h>
#include <string.h>
#include "common_module.h"
#include "atari_module.h"
#ifndef RUNTIME
#include "esp_heap_caps.h"
#endif

#define PASSED(now,at)      C65_PASSED(now,at)

//
//      The 2600's memory, 13 bits of address. The cartridge is the top 4K, 16 pages of 256 bytes, and a page is NULL if the board wants to
//      know when it is used.
//
typedef struct _VCSBOARD {
    const char *name;
    bool isWatched;                                                                 // It must see every cycle
    void (*reset)(void);
    int (*read)(uint32_t address);                                                  // 0x1000 to 0x1FFF, for pages that are NULL. -1 : nothing answers
    void (*write)(uint32_t address,uint8_t d);
    void (*low)(uint32_t address,int d);                                            // Any other address, but for memory in pages 0 and 1. d : what is written, or -1
    int (*watch)(uint32_t address,int d);                                           // If it is watched : each cycle. d is what is written, or -1 ; its answer as read's
} VCSBOARD;
extern const VCSBOARD vcsBoards[];
extern const VCSBOARD *vcsBoard;
extern const uint8_t *vcsRead[32];
extern uint8_t *vcsWrite[32];
extern uint8_t vcsRAM[128];
extern int vcsBank;                                                                 // For the debugger
uint8_t VCSSlowRead(uint32_t address);
void VCSSlowWrite(uint32_t address,uint8_t data);
void VCSWait(void);                                                                 // WSYNC
void VCSWatchedRun(void);
void VCSWatchedReset(bool isPower);
int VCSFindBoard(const char *name);                                                 // Its number
int VCSGuessBoard(const uint8_t *data,int size);                                    // -1 : it isn't one that works, and vcsWhy says what
extern const char *vcsWhy;
void VCSGuessPorts(const char *name,const uint8_t *data,int size,int ports[2]);
int VCSMeasure(void);                                                               // Run it, and say how many lines there are in a frame

//
//      The 7800's cartridges : what the header says, and one of the ways to change banks
//
enum {
    PRO_POKEY_4000 = 0x0001,PRO_SUPERGAME = 0x0002,PRO_RAM_4000 = 0x0004,PRO_ROM_4000 = 0x0008,PRO_BANK6_4000 = 0x0010,PRO_BANKED_RAM = 0x0020,
    PRO_POKEY_450 = 0x0040,PRO_MIRROR_RAM = 0x0080,PRO_ACTIVISION = 0x0100,PRO_ABSOLUTE = 0x0200,PRO_POKEY_440 = 0x0400,PRO_YM2151 = 0x0800,
    PRO_SOUPER = 0x1000,PRO_BANKSETS = 0x2000,PRO_HALT_RAM = 0x4000,PRO_POKEY_800 = 0x8000
};
extern const uint8_t *proRead[256];
extern uint8_t *proWrite[256];
void PBKReset(void);                                                                // Power on : its first bank
void PBKMap(void);                                                                  // Put the cartridge in the memory map, with the bank it has
void PBKWrite(uint32_t address,uint8_t d);                                          // 0x400 up, if it isn't memory
int PBKRead(uint32_t address);                                                      // -1 : nothing answers
void PBKLines(int n,char *buffer);
extern int proChips;                                                                // Which POKEYs, for AUD_CHIPS
