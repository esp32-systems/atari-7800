// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      tia.c
//      Purpose :   The TIA's picture, to the colour clock
//      Date :      28th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      A real one has five moving objects, each with a counter that goes round in 160 clocks, a line's worth. It only counts while there is
//      a picture, so an object stays where it is. When the counter gets to certain values its drawing starts, a few clocks later. RESxx
//      puts the counter back, and so says where it is. HMOVE gives the counters up to 15 more clocks while the line is
//      blank, and makes the blank 8 longer.
//
//      Nothing here is done a clock at a time. Each object is a counter and how far its drawing has got, and is only brought up to date
//      when something that matters to it is written, or the line ends. Then it is a few steps : to its next start, or its last
//      pixel. Its pixels are put in a mask, a bit for each, which makes collisions an "and".
//
//      The times that writes take to be seen are the ones that programs have shown : a player's pattern 1 clock, the playfield 2 (and it is
//      looked at every 4 pixels), HMOVE 6.
//

#include <stddef.h>
#include <string.h>
#include "common_module.h"
#include "tia_module.h"

#define NO_SCAN         (-100)
#define COUNT           (160)                                                       // An object's counter goes round at
#define MAIN            (156)                                                       // and this is where its first copy starts
#define MOVE_DELAY      (6)                                                         // From writing HMOVE to its starting
#define COMB            (8)                                                         // How much longer the blank is
#define PASSED(now,at)  ((int32_t)((uint32_t)(now) - (uint32_t)(at)) >= 0)

TIA tia;

static const int16_t copies[8][4] = {
    { MAIN,-1 },{ 12,MAIN,-1 },{ 28,MAIN,-1 },{ 12,28,MAIN,-1 },{ 60,MAIN,-1 },{ MAIN,-1 },{ 28,60,MAIN,-1 },{ MAIN,-1 }
};
static const uint8_t scales[8] = { 0,0,0,0,0,1,0,2 };
static uint8_t mirror[256];                                                         // A byte the other way round
static uint16_t twice[256];                                                         // Each bit twice

// *******************************************************************************************
//
//                                    One of the five objects
//
// *******************************************************************************************

static inline void _Put(uint32_t *mask,int x,uint32_t bits) {
    mask[x >> 5] |= bits << (x & 31);
    if ((x & 31) != 0 && (x >> 5) < TIA_WORDS - 1) mask[(x >> 5) + 1] |= bits >> (32 - (x & 31));
}

/**
 * @brief      Give an object some clocks.
 *
 * @param      o      The object
 * @param[in]  count  How many
 * @param[in]  x      The first one's pixel, or -1 if nothing is drawn
 */
static void KEEPINRAM(_Clock)(TIAOBJECT *o,int count,int x) {
    while (count > 0) {
        int step = COUNT;                                                           // To the next copy's start
        for (const int16_t *c = o->copies;*c >= 0;c++) {
            const int d = (*c >= o->counter) ? *c - o->counter : *c - o->counter + COUNT;
            if (d < step) step = d;
        }
        const bool isStart = ++step <= count;                                       // (The one that it starts in is counted.)
        if (!isStart) step = count;
        if (o->scan != NO_SCAN) {
            const int from = (o->scan < 0) ? 0 : o->scan;
            int to = o->scan + step;
            if (to > o->length) to = o->length;
            if (from < to && x >= 0 && o->bits != 0) {
                uint32_t bits = o->bits >> from;
                if (to - from < 32) bits &= (1u << (to - from)) - 1;
                if (bits != 0) _Put(o->mask,x + from - o->scan,bits);
            }
            o->scan += step;
            if (o->scan >= o->length) o->scan = NO_SCAN;
        }
        if (isStart) o->scan = o->start;
        o->counter += step;
        if (o->counter >= COUNT) o->counter -= COUNT;
        count -= step;
        if (x >= 0) x += step;
    }
}

/**
 * @brief      HMOVE, for one object, between two of the line's clocks. One is added every 4, until the number of them is the same as the
 *             object's. That is only looked at as each comes, so a number changed too late is missed, and it goes on moving : 17 a
 *             line, until there is another HMOVE (Cosmic Ark's stars).
 *
 * @return     How many clocks it adds, if the line is blank
 */
static int KEEPINRAM(_Move)(TIAOBJECT *o,int from,int to) {
    int added = 0;
    for (int h = (from + 3) & ~3;h < to;h += 4) {
        const uint32_t t = tia.lineAt + h;
        if (!PASSED(t,tia.moveAt)) continue;
        const uint32_t n = (t - tia.moveAt) >> 2;                                   // (After 15 it is 0, and stays there.)
        if (((n > 15) ? 0 : n) == o->motion) { o->isMoving = false;break; }
        added++;
    }
    return added;
}

/**
 * @brief      Bring an object up to a time, which is in this line or its end.
 */
static void KEEPINRAM(_Object)(TIAOBJECT *o,uint32_t until) {
    const int to = (int)(until - tia.lineAt);
    int from = (int)(o->at - tia.lineAt);
    if (from >= to) return;
    const int blank = tia.line->isComb ? TIA_BLANK + COMB : TIA_BLANK;
    if (from < blank) {
        const int end = (to < blank) ? to : blank;
        if (o->isMoving) _Clock(o,_Move(o,from,end),-1);
        from = end;
    }
    if (from < to) {
        if (o->isMoving) _Move(o,from,to);                                          // (In the picture they are lost among its own clocks.)
        _Clock(o,to - from,from - TIA_BLANK);
    }
    o->at = until;
}

static void KEEPINRAM(_AllObjects)(uint32_t until) { for (int i = 0;i < TIA_PF;i++) _Object(&tia.objects[i],until); }

// *******************************************************************************************
//
//                                         The playfield
//
// *******************************************************************************************

/**
 * @brief      Draw it as far as a pixel. Each of its own is 4 wide, and is looked at as that starts. Whether it is reflected is, as each half does.
 */
static void KEEPINRAM(_Playfield)(int to) {
    if (to > TIA_WIDTH) to = TIA_WIDTH;
    if (to <= tia.pfDone) return;
    uint32_t *mask = tia.line->masks[TIA_PF];
    for (int x = (tia.pfDone + 3) & ~3;x < to;x += 4) {
        if (x == 0) { tia.isReflected = false;if (to == TIA_WIDTH && tia.pfBits == 0) break; } // (Usually : all of it, and empty)
        if (x == TIA_WIDTH / 2) tia.isReflected = (tia.reg[CTRLPF] & 1) != 0;
        int n = x >> 2;
        if (n >= 20) n = tia.isReflected ? 39 - n : n - 20;
        if ((tia.pfBits >> n) & 1) mask[x >> 5] |= 0xFu << (x & 31);
    }
    tia.pfDone = to;
}

static void _SetPlayfield(int reg,uint8_t d,int x) {
    if (d == tia.reg[reg]) return;
    _Playfield(x + 2);
    tia.reg[reg] = d;
    tia.pfBits = (tia.reg[PF0] >> 4) | (mirror[tia.reg[PF1]] << 4) | (tia.reg[PF2] << 12);
}

// *******************************************************************************************
//
//                                          Collisions
//
// *******************************************************************************************

#define PAIRS           (15)
#define ALL_HITS        ((1u << PAIRS) - 1)
static const uint8_t pairs[PAIRS][2] = {                                            // Two for each register : its bits 7 and 6
    { TIA_M0,TIA_P1 },{ TIA_M0,TIA_P0 },{ TIA_M1,TIA_P0 },{ TIA_M1,TIA_P1 },{ TIA_P0,TIA_PF },{ TIA_P0,TIA_BL },{ TIA_P1,TIA_PF },{ TIA_P1,TIA_BL },
    { TIA_M0,TIA_PF },{ TIA_M0,TIA_BL },{ TIA_M1,TIA_PF },{ TIA_M1,TIA_BL },{ TIA_BL,TIA_PF },{ TIA_P0,TIA_P1 },{ TIA_M0,TIA_M1 }
};
static uint16_t hitsOf[1 << TIA_OBJECTS];                                           // By which objects are lit : what of the pairs they are

/**
 * @brief      Look for collisions as far as a pixel. Everything must have been drawn that far. There are none while the picture is dark.
 */
static void KEEPINRAM(_Collide)(int to) {
    const int from = tia.hitsDone;
    if (to > TIA_WIDTH) to = TIA_WIDTH;
    if (to <= from) return;
    tia.hitsDone = to;
    if (tia.isDark || tia.hits == ALL_HITS) return;
    const uint32_t (*m)[TIA_WORDS] = tia.line->masks;
    for (int w = from >> 5;w <= (to - 1) >> 5;w++) {
        uint32_t use = 0xFFFFFFFF;
        if (w == from >> 5) use &= 0xFFFFFFFFu << (from & 31);
        if (w == (to - 1) >> 5) use &= 0xFFFFFFFFu >> (31 - ((to - 1) & 31));
        int lit = 0,lots = 0;
        for (int i = 0;i < TIA_OBJECTS;i++) if (m[i][w] & use) { lit |= 1 << i;lots++; }
        if (lots < 2 || (hitsOf[lit] & ~tia.hits) == 0) continue;
        for (int p = 0;p < PAIRS;p++) if (m[pairs[p][0]][w] & m[pairs[p][1]][w] & use) tia.hits |= 1u << p;
    }
}

static void _CollideNow(uint32_t now) {
    const int x = (int)(now - tia.lineAt) - TIA_BLANK;
    if (x <= 0) return;
    _AllObjects(now);_Playfield(x);_Collide(x);
}

uint8_t TIACollisions(int reg,uint32_t now) {
    TIARun(now);_CollideNow(now);
    if (reg == 6) return (tia.hits & (1u << 12)) ? 0x80 : 0;                        // (CXBLPF hasn't a second)
    const int p = (reg == 7) ? 13 : reg * 2;
    return ((tia.hits & (1u << p)) ? 0x80 : 0) | ((tia.hits & (2u << p)) ? 0x40 : 0);
}

// *******************************************************************************************
//
//                                             Lines
//
// *******************************************************************************************

static void KEEPINRAM(_StartLine)(void) {
    TIALINE *l = tia.line = TIANextLine();
    memset(l->masks,0,sizeof(l->masks));
    for (int i = 0;i < 4;i++) l->colours[i] = tia.reg[COLUP0 + i];
    l->control = tia.reg[CTRLPF] & 6;l->isDark = tia.isDark;l->isComb = false;l->count = 0;
    for (int i = 0;i < TIA_PF;i++) { tia.objects[i].mask = l->masks[i];tia.objects[i].at = tia.lineAt; }
    tia.pfDone = tia.hitsDone = 0;
}

static void KEEPINRAM(_StartMove)(uint32_t at,bool isComb) {
    _AllObjects(at);
    if (isComb) tia.line->isComb = true;
    tia.moveAt = tia.lineAt + ((at - tia.lineAt + 3) & ~3u);
    for (int i = 0;i < TIA_PF;i++) tia.objects[i].isMoving = true;
}

static void KEEPINRAM(_EndLine)(uint32_t at) {
    _AllObjects(at);_Playfield(TIA_WIDTH);_Collide(TIA_WIDTH);
    TIAShowLine(tia.row++);
    tia.lineAt = at;
    _StartLine();
    if (tia.isMovePending) {                                                        // One so late that it is only just in this line has no comb.
        tia.isMovePending = false;
        _StartMove(tia.pendingAt,tia.pendingAt != tia.lineAt);
    }
}

void KEEPINRAM(TIARun)(uint32_t now) { while (PASSED(now,tia.lineAt + TIA_LINE)) _EndLine(tia.lineAt + TIA_LINE); }

/**
 * @brief      A colour, or something else that core 1 uses, changes from a pixel on.
 */
static void KEEPINRAM(_Change)(int what,uint8_t value,int x) {
    TIALINE *l = tia.line;
    if (x <= 0) {
        if (what < TIA_CONTROL) l->colours[what] = value; else if (what == TIA_CONTROL) l->control = value; else l->isDark = value;
        return;
    }
    if (x >= TIA_WIDTH || l->count == TIA_CHANGES) return;
    l->changes[l->count].x = x;l->changes[l->count].what = what;l->changes[l->count++].value = value;
}

// *******************************************************************************************
//
//                                           Registers
//
// *******************************************************************************************

/**
 * @brief      What a player, a missile or the ball looks like has changed.
 */
static void KEEPINRAM(_SetPlayer)(int n) {
    const uint8_t g = (tia.reg[VDELP0 + n] & 1) ? tia.kept[n] : tia.shown[n],r = (tia.reg[REFP0 + n] & 8) ? g : mirror[g];
    const int scale = tia.scale[n];
    tia.objects[n].bits = (scale == 0) ? r : (scale == 1) ? twice[r] : (twice[twice[r] & 0xFF] | ((uint32_t)twice[twice[r] >> 8] << 16));
}
static void KEEPINRAM(_SetMissile)(int n) {
    TIAOBJECT *o = &tia.objects[TIA_M0 + n];
    o->bits = ((tia.reg[ENAM0 + n] & 2) && !(tia.reg[RESMP0 + n] & 2)) ? 0xFF : 0;
}
static void KEEPINRAM(_SetBall)(void) { tia.objects[TIA_BL].bits = ((tia.reg[VDELBL] & 1) ? tia.ballKept : tia.ballNew) ? 0xFF : 0; }

static void _SetSize(int n,uint8_t d,uint32_t now) {
    TIAOBJECT *p = &tia.objects[n],*m = &tia.objects[TIA_M0 + n];
    _Object(p,now + 1);_Object(m,now + 1);
    const int was = tia.scale[n],scale = scales[d & 7];
    if (p->scan != NO_SCAN && was != scale) {                                       // Part way through : it goes on from the same pixel.
        if (p->scan >= 0) p->scan = (p->scan >> was) << scale;
        else p->scan += (was == 0) ? -1 : (scale == 0) ? 1 : 0;
    }
    tia.scale[n] = scale;
    p->copies = m->copies = copies[d & 7];
    p->length = 8 << scale;p->start = (scale == 0) ? -5 : -6;                       // Wide ones are a pixel later.
    m->length = 1 << ((d >> 4) & 3);
    _SetPlayer(n);
}

/**
 * @brief      RESxx : the counter goes back. It is a little further on if the line is blank, as the object isn't being given clocks.
 */
static void KEEPINRAM(_Place)(TIAOBJECT *o,uint32_t now) {
    _Object(o,now);
    const int h = (int)(now - tia.lineAt),blank = tia.line->isComb ? TIA_BLANK + COMB : TIA_BLANK;
    o->counter = (h >= blank) ? 157 : (h >= 73) ? 158 : 159;
    if (o == &tia.objects[TIA_BL]) o->scan = o->start + o->counter - 157;           // Only the ball is drawn at once, so there can be many in a line.
}

/**
 * @brief      RESMPx : the missile is hidden, and when it is let go it is in the middle of its player.
 */
static void _Lock(int n,uint8_t d,uint32_t now) {
    static const uint8_t middles[3] = { 5,9,12 };
    TIAOBJECT *p = &tia.objects[n],*m = &tia.objects[TIA_M0 + n];
    _Object(p,now);_Object(m,now);
    if ((tia.reg[RESMP0 + n] & 2) && !(d & 2)) { m->counter = (p->counter + COUNT - middles[tia.scale[n]]) % COUNT;m->scan = NO_SCAN; }
    tia.reg[RESMP0 + n] = d;
    _SetMissile(n);
}

static void _SetMotion(int n,uint8_t d,uint32_t now) {
    TIAOBJECT *o = &tia.objects[n];
    _Object(o,now + 2);
    o->motion = (d >> 4) ^ 8;
}

void KEEPINRAM(TIAWrite)(int reg,uint8_t d,uint32_t now) {
    TIARun(now);
    const int x = (int)(now - tia.lineAt) - TIA_BLANK;
    switch (reg) {
        case VSYNC:
            if (((d & 2) != 0) != tia.isVSync) { tia.isVSync = (d & 2) != 0;TIASync(tia.isVSync,now); }
            break;
        case VBLANK:
            if (((d & 2) != 0) != tia.isDark) { _CollideNow(now + 1);tia.isDark = (d & 2) != 0;_Change(TIA_DARK,tia.isDark,x + 1); }
            if ((d & 0x80) != 0) tia.isDumped = true;
            else if (tia.isDumped) { tia.isDumped = false;tia.dumpAt = now; }
            if (!(d & 0x40)) tia.latched[0] = tia.latched[1] = false;
            break;
        case RSYNC: {                                                               // The line starts again, 3 clocks later. (Few use it, by mistake)
            if (x + TIA_BLANK >= TIA_LINE - 3) break;
            _CollideNow(now);
            const uint32_t to = now + 3 - TIA_LINE;
            tia.lineAt = to;
            for (int i = 0;i < TIA_PF;i++) tia.objects[i].at = now + 3;
            tia.pfDone = tia.hitsDone = TIA_WIDTH;
            break;
        }
        case NUSIZ0: case NUSIZ1:   if (d != tia.reg[reg]) _SetSize(reg - NUSIZ0,d,now);break;
        case COLUP0: case COLUP1: case COLUPF: case COLUBK:
            if (((d ^ tia.reg[reg]) & 0xFE) != 0) _Change(reg - COLUP0,d & 0xFE,x);
            d &= 0xFE;
            break;
        case CTRLPF:
            if (((d ^ tia.reg[reg]) & 0x30) != 0) { _Object(&tia.objects[TIA_BL],now + 1);tia.objects[TIA_BL].length = 1 << ((d >> 4) & 3); }
            if (((d ^ tia.reg[reg]) & 1) != 0 && x > 0) _Playfield(x);
            if (((d ^ tia.reg[reg]) & 6) != 0) _Change(TIA_CONTROL,d & 6,x);
            break;
        case REFP0: case REFP1:     _Object(&tia.objects[reg - REFP0],now + 1);tia.reg[reg] = d;_SetPlayer(reg - REFP0);break;
        case PF0: case PF1: case PF2: _SetPlayfield(reg,d,x);break;
        case RESP0: case RESP1: case RESM0: case RESM1: case RESBL: _Place(&tia.objects[reg - RESP0],now);break;
        case GRP0: case GRP1: {                                                     // Writing either also moves the other's to its old one.
            const int n = reg - GRP0;
            _Object(&tia.objects[n],now + 1);
            tia.shown[n] = d;_SetPlayer(n);
            if (tia.kept[n ^ 1] != tia.shown[n ^ 1]) {
                _Object(&tia.objects[n ^ 1],now + 1);
                tia.kept[n ^ 1] = tia.shown[n ^ 1];_SetPlayer(n ^ 1);
            }
            if (n == 1 && tia.ballKept != tia.ballNew) { _Object(&tia.objects[TIA_BL],now + 1);tia.ballKept = tia.ballNew;_SetBall(); }
            break;
        }
        case ENAM0: case ENAM1:     _Object(&tia.objects[TIA_M0 + reg - ENAM0],now + 1);tia.reg[reg] = d;_SetMissile(reg - ENAM0);break;
        case ENABL:                 _Object(&tia.objects[TIA_BL],now + 1);tia.ballNew = (d & 2) != 0;_SetBall();break;
        case HMP0: case HMP1: case HMM0: case HMM1: case HMBL: _SetMotion(reg - HMP0,d,now);break;
        case VDELP0: case VDELP1:   _Object(&tia.objects[reg - VDELP0],now + 1);tia.reg[reg] = d;_SetPlayer(reg - VDELP0);break;
        case VDELBL:                _Object(&tia.objects[TIA_BL],now + 1);tia.reg[reg] = d;_SetBall();break;
        case RESMP0: case RESMP1:   _Lock(reg - RESMP0,d,now);break;
        case HMOVE:
            if (x + TIA_BLANK + MOVE_DELAY >= TIA_LINE) { tia.isMovePending = true;tia.pendingAt = now + MOVE_DELAY; }
            else _StartMove(now + MOVE_DELAY,x + MOVE_DELAY < 0);
            break;
        case HMCLR:                 for (int i = 0;i < TIA_PF;i++) _SetMotion(i,0,now);break;
        case CXCLR:                 _CollideNow(now);tia.hits = 0;break;
        case AUDC0 ... AUDV1:       TIASoundWrite(reg,d,now);break;
    }
    tia.reg[reg & 0x3F] = d;
}

bool TIAButton(int n,bool isPressed) {
    if (!(tia.reg[VBLANK] & 0x40)) return !isPressed;
    if (isPressed) tia.latched[n] = true;
    return !tia.latched[n];
}

void TIAReset(uint32_t now) {
    for (int i = 0;i < 256;i++) {
        mirror[i] = twice[i] = 0;
        for (int b = 0;b < 8;b++) if ((i >> b) & 1) { mirror[i] |= 0x80 >> b;twice[i] |= 3 << (b * 2); }
    }
    for (int i = 0;i < 1 << TIA_OBJECTS;i++) {
        hitsOf[i] = 0;
        for (int p = 0;p < PAIRS;p++) if (((i >> pairs[p][0]) & 1) && ((i >> pairs[p][1]) & 1)) hitsOf[i] |= 1 << p;
    }
    memset(&tia,0,sizeof(tia));
    tia.lineAt = tia.moveAt = tia.dumpAt = now;
    for (int i = 0;i < TIA_PF;i++) {
        TIAOBJECT *o = &tia.objects[i];
        o->copies = copies[0];o->scan = NO_SCAN;o->motion = 8;
        o->start = (i < TIA_M0) ? -5 : -4;o->length = (i < TIA_M0) ? 8 : 1;
    }
    _StartLine();
}
