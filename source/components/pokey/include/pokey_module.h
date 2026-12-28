// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      pokey_module.h
//      Purpose :   POKEY : its random numbers and sound, as a cartridge has it, interface
//      Date :      25th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once
#include <stdint.h>
#include <stdbool.h>

#define POK_CHANNELS    (4)
#define POK_LONG        (131071)                                                    // The noises' lengths
#define POK_SHORT       (511)
enum { POK_AUDF1 = 0,POK_AUDCTL = 8,POK_STIMER = 9,POK_RANDOM = 10,POK_SKCTL = 15 };

bool POKInitialise(void);                                                           // Tables
uint8_t POKNoise(uint32_t time,bool isShort);                                       // RANDOM, so many cycles after it started

typedef struct {
    uint8_t reg[16];
    uint32_t left[POK_CHANNELS];                                                    // Cycles until each next reaches zero
    uint8_t out[POK_CHANNELS],latch[2];
    uint32_t time;                                                                  // Of the noise, in cycles
} POKEYSOUND;

#define POK_MOST        (120)                                                       // What all four at their loudest are
uint32_t POKPeriod(const uint8_t *reg,int channel);                                 // Cycles from zero to zero
void POKSoundReset(POKEYSOUND *s);
void POKSoundWrite(POKEYSOUND *s,int reg,uint8_t d);
int POKSoundRun(POKEYSOUND *s,int cycles);                                          // The level, 0 to POK_MOST, added up over that many
