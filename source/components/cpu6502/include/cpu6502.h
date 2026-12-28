// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      cpu6502.h
//      Purpose :   The 6502, with its decimal mode and undocumented opcodes, interface
//      Date :      27th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      The core is c65_execute.h. A machine includes it, and there can be several, but only one is running : c65.run and c65.reset.
//
//      A time is a count of the machine's own units, c65.step in a cycle, in 32 bits, so it goes round. Two are compared by their
//      difference, which is right if they are less than half of that apart : C65_FAR is what is so far away that it is never.
//

#pragma once

#include <stdint.h>
#include <stdbool.h>

#define C65_FAR             (0x3FFFFFFF)
#define C65_PASSED(now,at)  ((int32_t)((uint32_t)(now) - (uint32_t)(at)) >= 0)

typedef struct {
    uint32_t cycle;                                                                 // The one that this access is in, or the next
    int step;                                                                       // Units of time in a cycle
    void (*run)(void);                                                              // The machine's C65_RUN
    uint32_t attention;                                                             // The core looks at what follows after this
    uint32_t dmaAt;                                                                 // DMA wants to stop the processor from here
    uint32_t nmiAt,irqAt;                                                           // When these lines went low. It is far if they haven't
    uint32_t eventAt;                                                               // The machine has something to do
    uint8_t a,x,y,s,p;                                                              // Registers
    uint8_t bus;                                                                    // What was last on the data bus
    uint16_t pc;
    bool isMasked;                                                                  // I, kept up to date while it runs
    bool isJammed;                                                                  // An opcode that stops it until a reset
    bool isStopping;                                                                // C65Stop() was called
    uint8_t slip;                                                                   // The last was a branch that looks at interrupts early
    uint8_t delayed;                                                                // CLI, SEI, PLP : interrupts use the I of before. 2, or 3 if it was set
    uint8_t single;                                                                 // The debugger : one instruction (2), then stop (1)
    bool hasBreaks;                                                                 // There are breakpoints to look for
    int32_t breakAddress[2];
    bool breakHit;                                                                  // It stopped at one
} C65STATE;

extern C65STATE c65;

#define C65_P_N             (0x80)                                                  // Status register bits.
#define C65_P_V             (0x40)
#define C65_P_U             (0x20)                                                  // (Always 1)
#define C65_P_B             (0x10)
#define C65_P_D             (0x08)
#define C65_P_I             (0x04)
#define C65_P_Z             (0x02)
#define C65_P_C             (0x01)

static inline void C65Execute(void) { c65.run(); }                                  // Run until C65Stop()
void C65Stop(void);                                                                 // After this instruction
void C65Refresh(void);                                                              // One of the times above was changed

int C65Disassemble(uint16_t address,uint8_t (*read)(uint16_t),char *buffer);        // Its length ; 20 characters
