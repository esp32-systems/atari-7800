// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      riot.c
//      Purpose :   The 6532 (RIOT) : two ports and a timer
//      Date :      28th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      The timer goes down once in 1, 8, 64 or 1024 cycles until it gets to 0. After that it goes round once a cycle, so that a program
//      can see how late it is. Reading it then makes it go at its old rate again, from where it is.
//

#include "riot6532_module.h"

#define GOES_ROUND      (0x4000000)                                                 // Longer than this below 0 would come round again

void RIOReset(RIOT *r,uint32_t now,int unit) { *r = (RIOT){ .unit = unit,.shift = 10,.zeroAt = now + 1024 * 0x80 * unit }; }

/**
 * @brief      Cycles until it is below 0, or how many since then as a negative number
 */
static int32_t _Left(const RIOT *r,uint32_t now) {
    const int32_t left = (int32_t)(r->zeroAt - now);
    return (left > 0) ? (left + r->unit - 1) / r->unit : -(-left / r->unit);
}

uint8_t RIOTimer(const RIOT *r,uint32_t now) {
    const int32_t left = _Left(r,now);
    return (left > 0) ? (left - 1) >> r->shift : 0xFF - (-left & 0xFF);
}

uint8_t RIORead(RIOT *r,int address,uint32_t now,const uint8_t in[2]) {
    if (!(address & 4)) {                                                           // A port, or its directions
        const int n = (address >> 1) & 1;
        return (address & 1) ? r->direction[n] : (n == 0) ? (r->out[0] | ~r->direction[0]) & in[0] : (r->out[1] & r->direction[1]) | (in[1] & ~r->direction[1]);
    }
    const int32_t left = _Left(r,now);
    if (address & 1) return (left <= 0) ? 0x80 : 0;                                 // Its flag
    const uint8_t d = RIOTimer(r,now);
    if (left < 0) r->zeroAt = now + ((d + 1) << r->shift) * r->unit;                // From here it is slow again.
    return d;
}

void RIOWrite(RIOT *r,int address,uint8_t d,uint32_t now) {
    static const uint8_t shifts[4] = { 0,3,6,10 };
    if (!(address & 4)) { const int n = (address >> 1) & 1;if (address & 1) r->direction[n] = d; else r->out[n] = d;return; }
    if (!(address & 0x10)) return;                                                  // (PA7's edge, that nothing here uses)
    r->shift = shifts[address & 3];
    r->zeroAt = now + (1 + (d << r->shift)) * r->unit;                              // It goes down for the first time a cycle later.
}

void RIOKeep(RIOT *r,uint32_t now) {
    const int32_t since = (int32_t)(now - r->zeroAt);
    if (since > GOES_ROUND) r->zeroAt += since / (256 * r->unit) * (256 * r->unit);
}
