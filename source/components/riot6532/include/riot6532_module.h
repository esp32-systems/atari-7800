// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      riot6532_module.h
//      Purpose :   The 6532 (RIOT) : 128 bytes of RAM, two ports and a timer, interface
//      Date :      28th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      A time is in the machine's units, some number of them to one of its cycles, in 32 bits, and goes round. The machine has the RAM,
//      as the processor uses it directly.
//

#pragma once

#include <stdint.h>
#include <stdbool.h>

typedef struct {
    uint8_t out[2],direction[2];                                                    // The two ports
    uint32_t zeroAt;                                                                // When the timer is first below 0
    uint8_t shift;                                                                  // Its cycles are 1 << this
    int unit;                                                                       // Of time, in a cycle
} RIOT;

void RIOReset(RIOT *r,uint32_t now,int unit);
uint8_t RIORead(RIOT *r,int address,uint32_t now,const uint8_t in[2]);              // Address bits 0-4 are used. in is what is on the ports
void RIOWrite(RIOT *r,int address,uint8_t d,uint32_t now);
uint8_t RIOTimer(const RIOT *r,uint32_t now);
void RIOKeep(RIOT *r,uint32_t now);                                                 // Call it now and then : a time long ago would come round again
