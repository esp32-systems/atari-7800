// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      c65_state.c
//      Purpose :   6502 processor, its state and when to look at the interrupts
//      Date :      27th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#include "cpu6502.h"
#include "common_module.h"

C65STATE c65 = { .step = 1,.breakAddress = { -1,-1 },.dmaAt = C65_FAR,.nmiAt = C65_FAR,.irqAt = C65_FAR,.eventAt = C65_FAR };

/**
 * @brief      Work out when the core must next look round : at an interrupt (they are seen two cycles after the line changes), at
 *             the machine's event, or at once.
 */
void KEEPINRAM(C65Refresh)(void) {
    const uint32_t now = c65.cycle;
    int32_t wait = (int32_t)(c65.eventAt - now);
    const int32_t nmi = (int32_t)(c65.nmiAt + 2 * c65.step - now),irq = (int32_t)(c65.irqAt + 2 * c65.step - now);
    if (nmi < wait) wait = nmi;
    if (!c65.isMasked && irq < wait) wait = irq;
    if (c65.delayed != 0 || c65.single != 0 || c65.hasBreaks || c65.isJammed || c65.isStopping) wait = 0;
    c65.attention = now + ((wait > 0) ? wait : 0);
}

void KEEPINRAM(C65Stop)(void) { c65.isStopping = true;c65.attention = c65.cycle; }
