// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      maria.c
//      Purpose :   MARIA's lists, objects and time
//      Date :      28th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      The list of lists has 3 bytes for each zone : its height, whether it interrupts, whether it has holes, and where its objects are. An
//      object is 4 bytes, or 5 : where its pattern is, how wide, its palette, and how far across. The height goes down with each line,
//      and is added to the pattern's high byte, so patterns are upside down, 256 bytes from line to line.
//
//      Each byte of a pattern becomes 4 cells of 2 bits, or 2 cells of 4. A cell also has the palette, in 5 bits altogether. If the two
//      bits that are the colour are both 0 it isn't written, and what was there shows. The pixels of the 320 wide modes are made
//      from the same cells when they are shown, so they are transparent in pairs.
//
//      A hole is where an address has two of its bits set : nothing is there and no time is spent, so that a pattern can start on any
//      line without the memory above it being empty.
//

#include <stddef.h>
#include <string.h>
#include "common_module.h"
#include "maria_module.h"

#define START_TIME      (16)                                                        // For each line, with its end
#define ZONE_TIME       (8)                                                         // More, if it is a zone's last
#define FRAME_TIME      (8)                                                         // and more, for the first of a frame
#define MOST_TIME       (MAR_LINE - MAR_DMA_AT)

#define CTRL_WIDE_CHARS (0x10)
#define CTRL_KANGAROO   (0x04)

MARIA maria;

static inline uint8_t _Get(uint16_t address) {
    const uint8_t *p = marRead[address >> 8];
    return (p != NULL) ? p[address & 0xFF] : 0;
}

/**
 * @brief      The next zone.
 *
 * @return     true if it interrupts
 */
static bool KEEPINRAM(_Zone)(void) {
    const uint8_t d = _Get(maria.list);
    maria.objects = (_Get(maria.list + 1) << 8) | _Get(maria.list + 2);
    maria.list += 3;
    maria.offset = d & 15;
    maria.holes = (d & 0x40) ? 0x9000 : (d & 0x20) ? 0x8800 : 0;
    return (d & 0x80) != 0;
}

/**
 * @brief      A byte of a pattern
 */
static inline void _Byte(uint8_t *row,int x,uint8_t d,int palette,bool isSolid) {
    if (!maria.isWide) {
        if (d == 0 && !isSolid) return;
        for (int i = 0;i < 4;i++) { const int c = (d >> (6 - i * 2)) & 3;if (c != 0 || isSolid) row[(x + i) & 0xFF] = palette | c; }
    } else {
        if ((d & 0xC0) || isSolid) row[x & 0xFF] = (palette & 0x10) | (d & 0x0C) | (d >> 6);
        if ((d & 0x30) || isSolid) row[(x + 1) & 0xFF] = (palette & 0x10) | ((d & 3) << 2) | ((d >> 4) & 3);
    }
}

int KEEPINRAM(MARBuild)(bool *isInterrupt) {
    uint8_t *row = maria.rows[maria.building];
    const uint8_t control = maria.reg[MAR_CTRL];
    const bool isSolid = (control & CTRL_KANGAROO) != 0;
    int time = START_TIME;
    *isInterrupt = false;
    memset(row,0,MAR_CELLS);
    if (!maria.isStarted) {                                                         // The frame's first : where the lists are, and the first zone
        maria.list = (maria.reg[MAR_DPPH] << 8) | maria.reg[MAR_DPPL];
        maria.isStarted = true;
        *isInterrupt = _Zone();time += FRAME_TIME;
    }
    uint16_t at = maria.objects;
    while (time < MOST_TIME) {
        const uint8_t mode = _Get(at + 1);
        if ((mode & 0x5F) == 0) break;                                              // The end
        uint16_t from = _Get(at);
        int width,palette,x;
        bool isChars = false;
        if (mode & 0x1F) {
            width = mode;from |= _Get(at + 2) << 8;x = _Get(at + 3);
            at += 4;time += 8;
        } else {
            width = _Get(at + 3);from |= _Get(at + 2) << 8;x = _Get(at + 4);
            maria.isWide = (mode & 0x80) != 0;isChars = (mode & 0x20) != 0;
            at += 5;time += 10;
        }
        palette = (width >> 5) << 2;
        width = 32 - (width & 0x1F);
        const int step = maria.isWide ? 2 : 4;
        if (!isChars) {
            from += maria.offset << 8;
            if (maria.holes != 0 && (from & maria.holes) == maria.holes) { time += 3;continue; }
            for (;width > 0 && time < MOST_TIME;width--) { _Byte(row,x,_Get(from++),palette,isSolid);x += step;time += 3; }
        } else {
            const bool isTwo = (control & CTRL_WIDE_CHARS) != 0;
            const uint16_t base = (uint16_t)((maria.reg[MAR_CHBASE] + maria.offset) << 8);
            if (maria.holes != 0 && (base & maria.holes) == maria.holes) { time += isTwo ? 9 : 6;continue; }
            for (;width > 0 && time < MOST_TIME;width--) {
                uint16_t c = base | _Get(from++);
                _Byte(row,x,_Get(c++),palette,isSolid);x += step;time += 6;
                if (isTwo) { _Byte(row,x,_Get(c),palette,isSolid);x += step;time += 3; }
            }
        }
    }
    if (--maria.offset < 0) { *isInterrupt |= _Zone();time += ZONE_TIME; }
    return time;
}

void KEEPINRAM(MARStartFrame)(void) { maria.isStarted = false; }

void KEEPINRAM(MARStartLine)(bool isPicture) {
    MARLINE *l = &maria.line;
    if (isPicture) memcpy(l->cells,maria.rows[maria.building],MAR_CELLS); else memset(l->cells,0,MAR_CELLS);
    maria.building ^= 1;
    memcpy(l->colours,maria.reg + 0x20,32);
    for (int i = 0;i < 32;i += 4) l->colours[i] = maria.reg[MAR_BACKGROUND];        // (Those are other registers.)
    l->control = maria.reg[MAR_CTRL];l->count = 0;
}

void KEEPINRAM(MARWrite)(int reg,uint8_t d,int at) {
    const uint8_t was = maria.reg[reg];
    maria.reg[reg] = d;
    if (d == was || !((reg & 3) != 0 || reg == MAR_BACKGROUND || reg == MAR_CTRL)) return;
    MARLINE *l = &maria.line;
    const int x = at - MAR_PICTURE_AT;
    if (x <= 0) {
        if (reg == MAR_CTRL) l->control = d;
        else if (reg == MAR_BACKGROUND) for (int i = 0;i < 32;i += 4) l->colours[i] = d;
        else l->colours[reg - 0x20] = d;
    } else if (x < MAR_WIDTH && l->count < MAR_CHANGES) {
        l->changes[l->count].x = x;l->changes[l->count].reg = reg;l->changes[l->count++].value = d;
    }
}

void MARReset(void) { memset(&maria,0,sizeof(maria));maria.reg[MAR_CTRL] = 0x60; }
