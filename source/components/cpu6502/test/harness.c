// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      harness.c
//      Purpose :   Tests the 6502 core against SingleStepTests' 6502 (every opcode, decimal mode too).
//      Date :      28th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Each file is one opcode's tests, turned into numbers by fetch6502.py : the registers and
//      memory before and after, the writes in order, and the cycles. JAMs only have to stop.
//
//          harness <directory>
//

#include <stdio.h>
#include <string.h>
#include "common_module.h"
#include "cpu6502.h"

#define STEP            (3)

static uint8_t memory[0x10000];
static uint32_t writes[16];
static int writeCount;

static void _Write(uint32_t a,uint8_t d) {
    memory[a & 0xFFFF] = d;
    if (writeCount < 16) writes[writeCount] = ((a & 0xFFFF) << 8) | d;
    writeCount++;
}

#define C65_RUN                 _Run
#define C65_RESET               _Reset
#define C65_STEP                STEP
#define C65_ZERO(a)             ((uint8_t *)((c65.cycle & 0x80000000) ? memory : NULL)) // (Never : all of it is slow, to see the writes)
#define C65_PAGE_READ(a)        ((c65.cycle & 0x80000000) ? memory : NULL)
#define C65_PAGE_WRITE(a)       ((c65.cycle & 0x80000000) ? memory : NULL)
#define C65_SLOW_READ(a)        memory[(a) & 0xFFFF]
#define C65_SLOW_WRITE(a,d)     _Write(a,d)
#define C65_DMA(a)              { }
#define C65_HALT_WRITES         (0)
#define C65_EVENT()             { c65.eventAt = c65.cycle + C65_FAR;C65Stop(); }
static void _Run(void);
void _Reset(bool isPower);
#include "c65_execute.h"

int main(int argc,char *argv[]) {
    int total = 0,failedOpcodes = 0;
    _Reset(true);
    c65.step = STEP;c65.run = _Run;
    for (int op = 0;op < 256;op++) {
        char name[512];
        snprintf(name,sizeof(name),"%s/%02x.txt",argv[1],op);
        FILE *f = fopen(name,"r");
        if (f == NULL) { printf("No tests : %s\n",name);return 1; }
        unsigned r[6],e[6],a,d;int n,cycles,tests = 0,failed = 0;
        while (fscanf(f,"%u %u %u %u %u %u",&r[0],&r[1],&r[2],&r[3],&r[4],&r[5]) == 6) {
            c65.cycle = 0;c65.nmiAt = c65.irqAt = c65.dmaAt = c65.eventAt = C65_FAR;
            c65.pc = r[0];c65.s = r[1];c65.a = r[2];c65.x = r[3];c65.y = r[4];c65.p = r[5];
            c65.isJammed = false;c65.isStopping = false;c65.delayed = c65.slip = 0;
            if (fscanf(f,"%d",&n) != 1) return 1;
            while (n-- > 0) { if (fscanf(f,"%u %u",&a,&d) != 2) return 1;memory[a] = d; }
            writeCount = 0;
            const bool isJam = (op & 0x1F) == 0x12 || op == 0x02 || op == 0x22 || op == 0x42 || op == 0x62;
            c65.single = 2;c65.eventAt = 100 * STEP;
            C65Refresh();C65Execute();
            const int c = c65.cycle / STEP;
            bool jam = c65.isJammed,ok = true;
            for (int i = 0;i < 6;i++) if (fscanf(f,"%u",&e[i]) != 1) return 1;
            if (c65.pc != e[0] || c65.s != e[1] || c65.a != e[2] || c65.x != e[3] || c65.y != e[4] ||
                ((c65.p ^ e[5]) & 0xCF) != 0) ok = false;
            if (fscanf(f,"%d",&n) != 1) return 1;
            while (n-- > 0) { if (fscanf(f,"%u %u",&a,&d) != 2) return 1;if (memory[a] != d) ok = false; }
            if (fscanf(f,"%d",&n) != 1) return 1;
            if (n != writeCount) ok = false;
            for (int i = 0;i < n;i++) { if (fscanf(f,"%u %u",&a,&d) != 2) return 1;if (writes[i] != ((a << 8) | d)) ok = false; }
            if (fscanf(f,"%d",&cycles) != 1) return 1;
            if (c != cycles) ok = false;
            if (isJam) ok = jam; else if (jam) ok = false;
            if (!ok && failed++ == 0) {
                printf("$%02X : PC:%04X S:%02X A:%02X X:%02X Y:%02X P:%02X, %d cycles, should be PC:%04X S:%02X A:%02X X:%02X Y:%02X P:%02X, %d\n",
                       op,c65.pc,c65.s,c65.a,c65.x,c65.y,c65.p & 0xCF,c,e[0],e[1],e[2],e[3],e[4],e[5] & 0xCF,cycles);
            }
            tests++;
        }
        fclose(f);
        if (tests == 0) { printf("$%02X : no tests\n",op);failed = 1; }
        if (failed) { printf("$%02X : %d of %d wrong\n",op,failed,tests);failedOpcodes++; }
        total += tests;
    }
    printf("6502 %s : %d tests, %d opcodes wrong.\n",failedOpcodes ? "FAILED" : "passed",total,failedOpcodes);
    return failedOpcodes != 0;
}
