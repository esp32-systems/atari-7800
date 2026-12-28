// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      c65_execute.h
//      Purpose :   The 6502 (6507, and Atari's SALLY), exact to the cycle
//      Date :      27th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      This is included by a C file for each machine that has one, after defining how memory is read and written, so that is compiled
//      into it :
//
//          C65_RUN,C65_RESET           What the two functions are called
//          C65_STEP                    How long a cycle is, in the machine's units of time (a register can make it longer : it moves c65.cycle on)
//          C65_ZERO(a)                 A pointer to a byte of pages 0 and 1, or NULL if it isn't plain memory
//          C65_PAGE_READ(a)            A pointer to the 256 bytes that the address is in, or NULL
//          C65_PAGE_WRITE(a)
//          C65_SLOW_READ(a)            For those. c65.cycle is when this cycle begins, and c65.bus what was last on the bus
//          C65_SLOW_WRITE(a,d)
//          C65_DMA(a)                  c65.dmaAt has come : this access waits. It moves c65.cycle on
//          C65_HALT_WRITES             1 if a write can wait too (SALLY's HALT), 0 if not (RDY)
//          C65_EVENT()                 c65.eventAt has come
//
//      Every cycle of a 6502 reads or writes something, and each does here, in the right order, with the ones whose value isn't
//      used : a register may see them. So there is no table of cycles.
//
//      Two of the cycles of every instruction are the same : its opcode, and the byte after it, whether it wants that or not. They are
//      read before the instruction is looked at.
//
//      Interrupts : the 6502 looks at its lines at the end of an instruction's last but one cycle. The machine says when a line
//      went low (it can be told late, as only the time counts), and this works out whether that was soon enough.
//
//      It is the NES's a03_execute.h, with decimal mode, a cycle of any length, and slow registers in page 0.
//

#include "cpu6502.h"

#define C65_LIKELY(x)   __builtin_expect(!!(x),1)
#define C65_UNLIKELY(x) __builtin_expect(!!(x),0)

//
//      Whether it is kept in internal RAM, which is some 60K.
//
#ifndef C65_KEEP
#define C65_KEEP(x)     KEEPINRAM(x)
#endif

//
//      What isn't quick is out of the way here, as reading and writing are in the processor some 600 times. Each gives back what cycle it is.
//
static uint32_t __attribute__((noinline)) C65_KEEP(_C65Wait)(uint32_t address,uint32_t cycle,uint32_t bus) {
    c65.cycle = cycle;c65.bus = bus;
    C65_DMA(address);
    return c65.cycle;
}
static uint32_t __attribute__((noinline)) C65_KEEP(_C65SlowRead)(uint32_t address,uint32_t cycle,uint32_t bus) {
    c65.cycle = cycle;c65.bus = bus;
    c65.bus = C65_SLOW_READ(address);
    return c65.cycle;
}
static uint32_t __attribute__((noinline)) C65_KEEP(_C65SlowWrite)(uint32_t address,uint32_t cycle,uint32_t bus) {
    c65.cycle = cycle;c65.bus = bus;
    C65_SLOW_WRITE(address,bus);
    return c65.cycle;
}

//
//      Reading and writing. cycle and bus are locals of C65_RUN().
//
#define WAITDMA(ad)     if (C65_UNLIKELY(C65_PASSED(cycle,c65.dmaAt))) cycle = _C65Wait(ad,cycle,bus);
#define WAITWRITE(ad)   if (C65_HALT_WRITES) { WAITDMA(ad); }
#define SLOWRD(ad)      { cycle = _C65SlowRead(ad,cycle,bus);bus = c65.bus; }
#define SLOWWR(ad)      { cycle = _C65SlowWrite(ad,cycle,bus); }
#define RD(ad) ({                                                                                           \
    const uint32_t _a = (ad);                                                                               \
    WAITDMA(_a);                                                                                            \
    const uint8_t *_p = C65_PAGE_READ(_a);                                                                  \
    if (C65_LIKELY(_p != NULL)) bus = _p[_a & 0xFF]; else SLOWRD(_a);                                       \
    cycle += C65_STEP;                                                                                      \
    bus; })
#define WR(ad,d) {                                                                                          \
    const uint32_t _a = (ad),_v = (d);                                                                      \
    WAITWRITE(_a);                                                                                          \
    bus = _v;                                                                                               \
    uint8_t *_p = C65_PAGE_WRITE(_a);                                                                       \
    if (C65_LIKELY(_p != NULL)) _p[_a & 0xFF] = bus; else SLOWWR(_a);                                       \
    cycle += C65_STEP; }
#define RDZ(ad) ({                                                                                          \
    const uint32_t _a = (ad);                                                                               \
    WAITDMA(_a);                                                                                            \
    const uint8_t *_p = C65_ZERO(_a);                                                                       \
    if (C65_LIKELY(_p != NULL)) bus = *_p; else SLOWRD(_a);                                                 \
    cycle += C65_STEP;                                                                                      \
    bus; })
#define WRZ(ad,d) {                                                                                         \
    const uint32_t _a = (ad),_v = (d);                                                                      \
    WAITWRITE(_a);                                                                                          \
    bus = _v;                                                                                               \
    uint8_t *_p = C65_ZERO(_a);                                                                             \
    if (C65_LIKELY(_p != NULL)) *_p = bus; else SLOWWR(_a);                                                 \
    cycle += C65_STEP; }

//
//      Flags held separately : N is bit 7 of fN, Z is set if fZ is zero, the others 0 or 1.
//
#define GETP()          ((fN & 0x80) | (fV << 6) | C65_P_U | (fD << 3) | (fI << 2) | ((fZ == 0) << 1) | fC)
#define SETP(n)         { const uint32_t _p = (n); fN = _p; fV = (_p >> 6) & 1; fD = (_p >> 3) & 1; \
                          fI = (_p >> 2) & 1; fZ = !(_p & C65_P_Z); fC = _p & 1; }
#define NZ(n)           { fN = fZ = (n); }

//
//      Addressing modes : t has the byte after the opcode. Those that add an index read the wrong page first, if the sum is
//      in another one ; those that write always do.
//
#define NEXT()          { pc = (pc + 1) & 0xFFFF; }
#define EA_ZP           { NEXT();ea = t; }
#define EA_ZPX          { NEXT();RDZ(t);ea = (t + x) & 0xFF; }
#define EA_ZPY          { NEXT();RDZ(t);ea = (t + y) & 0xFF; }
#define EA_ABS          { NEXT();ea = t | (RD(pc) << 8);NEXT(); }
#define INDEXED(b,i)    { ea = ((b) + (i)) & 0xFFFF;if (((b) ^ ea) & 0xFF00) RD(((b) & 0xFF00) | (ea & 0xFF)); }
#define INDEXEDW(b,i)   { ea = ((b) + (i)) & 0xFFFF;RD(((b) & 0xFF00) | (ea & 0xFF)); }
#define BASE_ABS        NEXT();t |= RD(pc) << 8;NEXT();
#define BASE_IZY        NEXT();{ const uint32_t _z = t;t = RDZ(_z);t |= RDZ((_z + 1) & 0xFF) << 8; }
#define EA_ABX          { BASE_ABS;INDEXED(t,x); }
#define EA_ABY          { BASE_ABS;INDEXED(t,y); }
#define EA_ABXW         { BASE_ABS;INDEXEDW(t,x); }
#define EA_ABYW         { BASE_ABS;INDEXEDW(t,y); }
#define EA_IZX          { NEXT();RDZ(t);t += x;ea = RDZ(t & 0xFF);ea |= RDZ((t + 1) & 0xFF) << 8; }
#define EA_IZY          { BASE_IZY;INDEXED(t,y); }
#define EA_IZYW         { BASE_IZY;INDEXEDW(t,y); }

#define PUSH(n)         { WRZ(0x100 | s,(n));s = (s - 1) & 0xFF; }
#define POP(r)          { s = (s + 1) & 0xFF;r = RDZ(0x100 | s); }

//
//      A branch that is taken in the same page looks at the interrupts a cycle early. It only matters if there is something to look at.
//
#define BRANCH(cond) {                                                                                      \
    NEXT();                                                                                                 \
    if (cond) {                                                                                             \
        const uint32_t _t = (pc + (int8_t)t) & 0xFFFF;                                                      \
        RD(pc);                                                                                             \
        if ((pc ^ _t) & 0xFF00) { RD((pc & 0xFF00) | (_t & 0xFF)); }                                        \
        else if (C65_UNLIKELY(C65_PASSED(cycle,c65.attention))) c65.slip = 1;                               \
        pc = _t;                                                                                            \
    }                                                                                                       \
}

#define ADD(n)          { const uint32_t _m = (n),_t = a + _m + fC; fC = _t >> 8; fV = (((a ^ _t) & (_m ^ _t)) >> 7) & 1; a = _t & 0xFF; NZ(a); }
#define ADC(n)          { const uint32_t _n = (n);if (C65_UNLIKELY(fD)) ADCD(_n) else ADD(_n) }
#define SBC(n)          { const uint32_t _n = (n);if (C65_UNLIKELY(fD)) SBCD(_n) else ADD(_n ^ 0xFF) }
//
//      Decimal : Z is the binary sum's, and N and V what they are once the low digit is right. Subtracting sets them all as if it were binary.
//
#define ADCD(m) {                                                                                           \
    uint32_t _l = (a & 15) + ((m) & 15) + fC;                                                               \
    fZ = (a + (m) + fC) & 0xFF;                                                                             \
    if (_l > 9) _l += 6;                                                                                    \
    uint32_t _h = (a >> 4) + ((m) >> 4) + (_l > 15);                                                        \
    fN = _h << 4;fV = ((~(a ^ (m)) & (a ^ (_h << 4))) >> 7) & 1;                                            \
    if (_h > 9) _h += 6;                                                                                    \
    fC = _h > 15;a = ((_h << 4) | (_l & 15)) & 0xFF; }
#define SBCD(m) {                                                                                           \
    int _l = (int)(a & 15) - (int)((m) & 15) - 1 + (int)fC,_h = (int)(a >> 4) - (int)((m) >> 4);            \
    if (_l < 0) { _l -= 6;_h--; }                                                                           \
    if (_h < 0) _h -= 6;                                                                                    \
    ADD((m) ^ 0xFF);                                                                                        \
    a = ((_h << 4) | (_l & 15)) & 0xFF; }
#define CMP(r,n)        { const uint32_t _t = (r) - (n); fC = (_t >> 31) ^ 1; NZ(_t & 0xFF); }
#define ORA             { a |= m; NZ(a); }
#define AND             { a &= m; NZ(a); }
#define EOR             { a ^= m; NZ(a); }
#define ASL             { fC = m >> 7; m = (m << 1) & 0xFF; }
#define ROL             { m = (m << 1) | fC; fC = m >> 8; m &= 0xFF; }
#define LSR             { fC = m & 1; m >>= 1; }
#define ROR             { m |= fC << 8; fC = m & 1; m >>= 1; }
#define INC             { m = (m + 1) & 0xFF; }
#define DEC             { m = (m - 1) & 0xFF; }
#define ARR {                                                                                               \
    const uint32_t _t = a & m,_c = fC;                                                                      \
    a = (_t >> 1) | (_c << 7);NZ(a);                                                                        \
    if (!fD) { fC = (a >> 6) & 1;fV = ((a >> 6) ^ (a >> 5)) & 1; }                                          \
    else {                                                                                                  \
        fV = ((a ^ _t) >> 6) & 1;                                                                           \
        if ((_t & 15) + (_t & 1) > 5) a = (a & 0xF0) | ((a + 6) & 15);                                      \
        fC = (_t & 0xF0) + (_t & 0x10) > 0x50;                                                              \
        if (fC) a = (a + 0x60) & 0xFF;                                                                      \
    } }

//
//      What most instructions do is after the address is known, and is the same for all of them. So those that aren't common go to one place for
//      it (change, changeZero, read and alu below), where bits 5 to 7 of the opcode say what it is. That halves the size of this.
//
#define ALU_GROUP(base,OP)                                                                                  \
    case base+0x01: EA_IZX; goto read;                                                                      \
    case base+0x05: EA_ZP;  m = RDZ(ea); OP; break;                                                         \
    case base+0x09: NEXT(); m = t; OP; break;                                                               \
    case base+0x0D: EA_ABS; m = RD(ea); OP; break;                                                          \
    case base+0x11: EA_IZY; goto read;                                                                      \
    case base+0x15: EA_ZPX; m = RDZ(ea); OP; break;                                                         \
    case base+0x19: EA_ABY; goto read;                                                                      \
    case base+0x1D: EA_ABX; goto read;

//
//      Those that change memory write what they read back first. The undocumented ones (the odd columns) do that, then an ALU instruction.
//
#define CHANGEALL                                                                                           \
    case 0x06: case 0x26: case 0x46: case 0x66: case 0xC6: case 0xE6: EA_ZP; goto changeZero;                \
    case 0x16: case 0x36: case 0x56: case 0x76: case 0xD6: case 0xF6: EA_ZPX; goto changeZero;               \
    case 0x0E: case 0x2E: case 0x4E: case 0x6E: case 0xCE: case 0xEE: EA_ABS; goto change;                   \
    case 0x1E: case 0x3E: case 0x5E: case 0x7E: case 0xDE: case 0xFE: EA_ABXW; goto change;                  \
    case 0x03: case 0x23: case 0x43: case 0x63: case 0xC3: case 0xE3: EA_IZX; goto change;                   \
    case 0x07: case 0x27: case 0x47: case 0x67: case 0xC7: case 0xE7: EA_ZP; goto changeZero;                \
    case 0x0F: case 0x2F: case 0x4F: case 0x6F: case 0xCF: case 0xEF: EA_ABS; goto change;                   \
    case 0x13: case 0x33: case 0x53: case 0x73: case 0xD3: case 0xF3: EA_IZYW; goto change;                  \
    case 0x17: case 0x37: case 0x57: case 0x77: case 0xD7: case 0xF7: EA_ZPX; goto changeZero;               \
    case 0x1B: case 0x3B: case 0x5B: case 0x7B: case 0xDB: case 0xFB: EA_ABYW; goto change;                  \
    case 0x1F: case 0x3F: case 0x5F: case 0x7F: case 0xDF: case 0xFF: EA_ABXW; goto change;
#define ALTER           switch (op >> 5) { case 0: ASL;break;case 1: ROL;break;case 2: LSR;break;case 3: ROR;break;case 6: DEC;break;case 7: INC;break; }

//
//      SHA, SHX, SHY, TAS : what is written is anded with the high byte of the address before indexing, plus 1. If the index took
//      it to another page, that is where it is written, too.
//
#define STORE_HIGH(value,i) {                                                                               \
    INDEXEDW(t,i);                                                                                          \
    const uint32_t _d = (value) & (((t >> 8) + 1) & 0xFF);                                                  \
    if ((t ^ ea) & 0xFF00) ea = (ea & 0xFF) | (_d << 8);                                                    \
    WR(ea,_d); }

//
//      ESP-IDF builds with -fno-jump-tables.
//
#define C65_JUMPTABLE   __attribute__((optimize("jump-tables","tree-switch-conversion")))

/**
 * @brief      Something is due. Everything is in c65.
 *
 * @return     0 to go on, 1 for an interrupt (whichever), 2 to stop
 */
static int C65_KEEP(_C65Attend)(void) {
    C65STATE *c = &c65;
    while (true) {
        while (C65_PASSED(c->cycle,c->eventAt)) C65_EVENT();
        if (c->isStopping) { c->isStopping = false;return 2; }
        if (!c->isJammed) break;
        c->cycle = c->eventAt;                                                      // Nothing but time passes.
    }
    if (c->single == 1) { c->single = 0;return 2; }
    if (c->hasBreaks && (c->pc == c->breakAddress[0] || c->pc == c->breakAddress[1])) { c->breakHit = true;return 2; }
    if (c->single == 2) c->single = 1;
    const int32_t needed = (2 + c->slip) * C65_STEP;
    const bool isMasked = c->delayed ? (c->delayed & 1) : c->isMasked;
    c->slip = c->delayed = 0;
    const bool isTaken = (int32_t)(c->cycle - c->nmiAt) >= needed || (!isMasked && (int32_t)(c->cycle - c->irqAt) >= needed);
    C65Refresh();
    return isTaken ? 1 : 0;
}

/**
 * @brief      Which vector an interrupt or BRK uses, once two bytes are pushed : an NMI that comes before then has it.
 */
static uint32_t C65_KEEP(_C65Vector)(uint32_t cycle) {
    if ((int32_t)(cycle - c65.nmiAt) < C65_STEP) return 0xFFFE;
    c65.cycle = cycle;c65.nmiAt = cycle + C65_FAR;
    C65Refresh();
    return 0xFFFA;
}

#define MASK(n)         { fI = (n);c65.isMasked = fI;c65.cycle = cycle;C65Refresh(); }
#define DELAYED(n)      { c65.delayed = 2 | fI;MASK(n); }

/**
 * @brief      Run it until C65Stop() is called.
 */
C65_JUMPTABLE C65_KEEP(void C65_RUN(void)) {
    uint32_t a = c65.a,x = c65.x,y = c65.y,s = c65.s,pc = c65.pc;
    uint32_t cycle = c65.cycle,bus = c65.bus;
    uint32_t fN,fZ,fV,fD,fI,fC;
    uint32_t op,ea,m,t;
    SETP(c65.p);c65.isMasked = fI;
    C65Refresh();
    while (true) {
        if (C65_UNLIKELY(C65_PASSED(cycle,c65.attention))) {
            c65.a = a;c65.x = x;c65.y = y;c65.s = s;c65.pc = pc;c65.p = GETP();c65.cycle = cycle;c65.bus = bus;
            const int what = _C65Attend();
            cycle = c65.cycle;
            if (what == 2) return;
            if (what == 1) {
                RD(pc);RD(pc);
                PUSH(pc >> 8);PUSH(pc & 0xFF);
                const uint32_t vector = _C65Vector(cycle);
                PUSH(GETP());
                pc = RD(vector);pc |= RD(vector + 1) << 8;
                MASK(1);
                goto fetch;                                                         // An instruction is always run after it.
            }
        }
        fetch:
        op = RD(pc);NEXT();
        t = RD(pc);
        switch (op) {
            ALU_GROUP(0x00,ORA)
            ALU_GROUP(0x20,AND)
            ALU_GROUP(0x40,EOR)
            ALU_GROUP(0x60,goto alu)
            ALU_GROUP(0xA0,{ a = m;NZ(a); })                                        // LDA
            ALU_GROUP(0xC0,CMP(a,m))
            ALU_GROUP(0xE0,goto alu)
            CHANGEALL

            case 0x0A:  m = a;ASL;a = m;NZ(a);break;
            case 0x2A:  m = a;ROL;a = m;NZ(a);break;
            case 0x4A:  m = a;LSR;a = m;NZ(a);break;
            case 0x6A:  m = a;ROR;a = m;NZ(a);break;

            case 0x81:  EA_IZX;WR(ea,a);break;                                      // STA
            case 0x85:  EA_ZP;WRZ(ea,a);break;
            case 0x8D:  EA_ABS;WR(ea,a);break;
            case 0x91:  EA_IZYW;WR(ea,a);break;
            case 0x95:  EA_ZPX;WRZ(ea,a);break;
            case 0x99:  EA_ABYW;WR(ea,a);break;
            case 0x9D:  EA_ABXW;WR(ea,a);break;
            case 0x84:  EA_ZP;WRZ(ea,y);break;                                      // STY
            case 0x8C:  EA_ABS;WR(ea,y);break;
            case 0x94:  EA_ZPX;WRZ(ea,y);break;
            case 0x86:  EA_ZP;WRZ(ea,x);break;                                      // STX
            case 0x8E:  EA_ABS;WR(ea,x);break;
            case 0x96:  EA_ZPY;WRZ(ea,x);break;

            case 0xA2:  NEXT();x = t;NZ(x);break;                                   // LDX
            case 0xA6:  EA_ZP;x = RDZ(ea);NZ(x);break;
            case 0xAE:  EA_ABS;x = RD(ea);NZ(x);break;
            case 0xB6:  EA_ZPY;x = RDZ(ea);NZ(x);break;
            case 0xBE:  EA_ABY;x = RD(ea);NZ(x);break;
            case 0xA0:  NEXT();y = t;NZ(y);break;                                   // LDY
            case 0xA4:  EA_ZP;y = RDZ(ea);NZ(y);break;
            case 0xAC:  EA_ABS;y = RD(ea);NZ(y);break;
            case 0xB4:  EA_ZPX;y = RDZ(ea);NZ(y);break;
            case 0xBC:  EA_ABX;y = RD(ea);NZ(y);break;

            case 0xE0:  NEXT();CMP(x,t);break;                                      // CPX
            case 0xE4:  EA_ZP;m = RDZ(ea);CMP(x,m);break;
            case 0xEC:  EA_ABS;m = RD(ea);CMP(x,m);break;
            case 0xC0:  NEXT();CMP(y,t);break;                                      // CPY
            case 0xC4:  EA_ZP;m = RDZ(ea);CMP(y,m);break;
            case 0xCC:  EA_ABS;m = RD(ea);CMP(y,m);break;
            case 0x24:  EA_ZP;m = RDZ(ea);fV = (m >> 6) & 1;fN = m;fZ = a & m;break; // BIT
            case 0x2C:  EA_ABS;m = RD(ea);fV = (m >> 6) & 1;fN = m;fZ = a & m;break;

            case 0xAA:  x = a;NZ(x);break;                                          // TAX TXA TAY TYA TSX TXS
            case 0x8A:  a = x;NZ(a);break;
            case 0xA8:  y = a;NZ(y);break;
            case 0x98:  a = y;NZ(a);break;
            case 0xBA:  x = s;NZ(x);break;
            case 0x9A:  s = x;break;
            case 0xE8:  x = (x + 1) & 0xFF;NZ(x);break;                             // INX DEX INY DEY
            case 0xCA:  x = (x - 1) & 0xFF;NZ(x);break;
            case 0xC8:  y = (y + 1) & 0xFF;NZ(y);break;
            case 0x88:  y = (y - 1) & 0xFF;NZ(y);break;

            case 0x18:  fC = 0;break;                                               // CLC SEC CLV CLD SED CLI SEI
            case 0x38:  fC = 1;break;
            case 0xB8:  fV = 0;break;
            case 0xD8:  fD = 0;break;
            case 0xF8:  fD = 1;break;
            case 0x58:  DELAYED(0);break;
            case 0x78:  DELAYED(1);break;

            case 0x10:  BRANCH(!(fN & 0x80));break;                                 // BPL BMI BVC BVS BCC BCS BNE BEQ
            case 0x30:  BRANCH(fN & 0x80);break;
            case 0x50:  BRANCH(!fV);break;
            case 0x70:  BRANCH(fV);break;
            case 0x90:  BRANCH(!fC);break;
            case 0xB0:  BRANCH(fC);break;
            case 0xD0:  BRANCH(fZ != 0);break;
            case 0xF0:  BRANCH(fZ == 0);break;

            case 0x4C:  NEXT();pc = t | (RD(pc) << 8);break;                        // JMP
            case 0x6C:  NEXT();t |= RD(pc) << 8;m = RD(t);pc = m | (RD((t & 0xFF00) | ((t + 1) & 0xFF)) << 8);break; // (In the same page)
            case 0x20:                                                              // JSR
                NEXT();RDZ(0x100 | s);
                PUSH(pc >> 8);PUSH(pc & 0xFF);
                pc = t | (RD(pc) << 8);
                break;
            case 0x60:  RDZ(0x100 | s);POP(pc);POP(m);pc |= m << 8;RD(pc);NEXT();break; // RTS
            case 0x40:                                                              // RTI. I is changed at once
                RDZ(0x100 | s);POP(m);SETP(m);
                POP(pc);POP(m);pc |= m << 8;
                MASK(fI);
                break;
            case 0x00: {                                                            // BRK
                NEXT();
                PUSH(pc >> 8);PUSH(pc & 0xFF);
                const uint32_t vector = _C65Vector(cycle);
                PUSH(GETP() | C65_P_B);
                pc = RD(vector);pc |= RD(vector + 1) << 8;
                MASK(1);
                if (C65_PASSED(cycle,c65.attention)) c65.slip = 200;                // (It doesn't look at interrupts at its end.)
                break;
            }
            case 0x48:  PUSH(a);break;                                              // PHA PLA PHP PLP
            case 0x68:  RDZ(0x100 | s);POP(a);NZ(a);break;
            case 0x08:  PUSH(GETP() | C65_P_B);break;
            case 0x28: {
                RDZ(0x100 | s);POP(m);
                const uint32_t was = fI;
                SETP(m);m = fI;fI = was;
                DELAYED(m);
                break;
            }
            //
            //      The undocumented ones
            //
            case 0xEA: case 0x1A: case 0x3A: case 0x5A: case 0x7A: case 0xDA: case 0xFA: break; // NOP
            case 0x80: case 0x82: case 0x89: case 0xC2: case 0xE2: NEXT();break;    // NOP #n
            case 0x04: case 0x44: case 0x64: EA_ZP;RDZ(ea);break;                   // NOP zp
            case 0x14: case 0x34: case 0x54: case 0x74: case 0xD4: case 0xF4: EA_ZPX;RDZ(ea);break;
            case 0x0C:  EA_ABS;RD(ea);break;
            case 0x1C: case 0x3C: case 0x5C: case 0x7C: case 0xDC: case 0xFC: EA_ABX;RD(ea);break;
            case 0xA3:  EA_IZX;a = x = RD(ea);NZ(a);break;                          // LAX
            case 0xA7:  EA_ZP;a = x = RDZ(ea);NZ(a);break;
            case 0xAF:  EA_ABS;a = x = RD(ea);NZ(a);break;
            case 0xB3:  EA_IZY;a = x = RD(ea);NZ(a);break;
            case 0xB7:  EA_ZPY;a = x = RDZ(ea);NZ(a);break;
            case 0xBF:  EA_ABY;a = x = RD(ea);NZ(a);break;
            case 0x83:  EA_IZX;WR(ea,a & x);break;                                  // SAX
            case 0x87:  EA_ZP;WRZ(ea,a & x);break;
            case 0x8F:  EA_ABS;WR(ea,a & x);break;
            case 0x97:  EA_ZPY;WRZ(ea,a & x);break;
            case 0x0B: case 0x2B: NEXT();a &= t;NZ(a);fC = a >> 7;break;            // ANC
            case 0x4B:  NEXT();m = a & t;LSR;a = m;NZ(a);break;                     // ALR
            case 0x6B:  NEXT();m = t;ARR;break;
            case 0xCB:  NEXT();m = a & x;CMP(m,t);x = (m - t) & 0xFF;break;         // AXS
            case 0xEB:  NEXT();m = t;goto alu;
            case 0xAB:  NEXT();a = x = (a | 0xEE) & t;NZ(a);break;                 // LAX #n and XAA depend on the chip. (This is what
            case 0x8B:  NEXT();a = (a | 0xEE) & x & t;NZ(a);break;                  // most chips do.)
            case 0xBB:  EA_ABY;a = x = s = s & RD(ea);NZ(a);break;                  // LAS
            case 0x9C:  BASE_ABS;STORE_HIGH(y,x);break;                             // SHY
            case 0x9E:  BASE_ABS;STORE_HIGH(x,y);break;                             // SHX
            case 0x9F:  BASE_ABS;STORE_HIGH(a & x,y);break;                         // SHA
            case 0x93:  BASE_IZY;STORE_HIGH(a & x,y);break;
            case 0x9B:  BASE_ABS;s = a & x;STORE_HIGH(s,y);break;                   // TAS
            case 0x02: case 0x12: case 0x22: case 0x32: case 0x42: case 0x52: case 0x62: case 0x72: case 0x92: case 0xB2: case 0xD2: case 0xF2:
                c65.isJammed = true;c65.cycle = cycle;C65Refresh();                 // It stops.
                break;
            //
            //      What they share
            //
            changeZero:
                m = RDZ(ea);WRZ(ea,m);
                ALTER;
                WRZ(ea,m);
                if (op & 1) goto alu;
                NZ(m);
                break;
            change:
                m = RD(ea);WR(ea,m);
                ALTER;
                WR(ea,m);
                if (op & 1) goto alu;
                NZ(m);
                break;
            read:
                m = RD(ea);
            alu:
                switch (op >> 5) {
                    case 0: ORA;break;
                    case 1: AND;break;
                    case 2: EOR;break;
                    case 3: ADC(m);break;
                    case 5: a = m;NZ(a);break;
                    case 6: CMP(a,m);break;
                    case 7: SBC(m);break;
                }
                break;
        }
    }
}

/**
 * @brief      Reset. The button leaves the registers alone, but S goes down 3, as in an interrupt that can't write.
 */
void C65_RESET(bool isPower) {
    if (isPower) { c65.a = c65.x = c65.y = 0;c65.s = 0;c65.p = C65_P_U; }
    c65.s -= 3;
    c65.p |= C65_P_I | C65_P_U;
    c65.isMasked = true;c65.isJammed = c65.isStopping = c65.breakHit = false;
    c65.slip = c65.delayed = c65.single = 0;c65.bus = 0;
    c65.nmiAt = c65.irqAt = c65.dmaAt = c65.cycle + C65_FAR;
    const uint8_t *p = C65_PAGE_READ(0xFFFC);
    const uint8_t low = (p != NULL) ? p[0xFC] : C65_SLOW_READ(0xFFFC),high = (p != NULL) ? p[0xFD] : C65_SLOW_READ(0xFFFD);
    c65.pc = low | (high << 8);
    c65.cycle += 7 * C65_STEP;
    C65Refresh();
}
