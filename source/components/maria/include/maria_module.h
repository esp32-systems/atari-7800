// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      maria_module.h
//      Purpose :   MARIA, the 7800's picture chip, interface
//      Date :      28th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Its picture is made of objects in lists, a list for each group of lines ("zone"). It stops the processor while it reads them, and puts what
//      they have in one of two rows of memory while it shows the other. A time here is in its own clocks, 454 in a line.
//

#pragma once

#include <stdint.h>
#include <stdbool.h>

#define MAR_LINE        (454)
#define MAR_CELLS       (160)
#define MAR_WIDTH       (320)
#define MAR_DMA_AT      (28)                                                        // When in a line it begins
#define MAR_PICTURE_AT  (134)                                                       // and when the picture does

enum { MAR_BACKGROUND = 0x20,MAR_WSYNC = 0x24,MAR_MSTAT = 0x28,MAR_DPPH = 0x2C,MAR_DPPL = 0x30,MAR_CHBASE = 0x34,MAR_OFFSET = 0x38,MAR_CTRL = 0x3C };

//
//      A line of the picture. A cell is two pixels of 320, and 5 bits : what they mean depends on CTRL's lowest two. Then the colours, 4 for each
//      palette with the first always the background's, and what changes in the line.
//
#define MAR_CHANGES     (40)
typedef struct {
    uint8_t cells[MAR_CELLS];
    uint8_t colours[32];
    uint8_t control;
    uint8_t count;
    struct { uint16_t x;uint8_t reg,value; } changes[MAR_CHANGES];                  // From a pixel of 320
} MARLINE;

#define MAR_LINE_SIZE(l)    ((int)offsetof(MARLINE,changes) + (l)->count * 4)       // What of it is used

typedef struct {
    uint8_t reg[0x40];                                                              // As written, from 0x20
    uint16_t list;                                                                  // The list of lists : the next zone's entry
    uint16_t objects;                                                               // This zone's list
    int offset;                                                                     // Lines left in it
    uint16_t holes;                                                                 // Address bits that make a hole, or 0
    bool isWide;                                                                    // The write mode, of 2 cells for each byte
    bool isStarted;                                                                 // In this frame
    uint8_t rows[2][256];                                                           // (Longer, as objects go off the side)
    int building;                                                                   // Which one is being filled
    MARLINE line;                                                                   // The one that is being shown
} MARIA;
extern MARIA maria;
extern const uint8_t *marRead[256];                                                 // The machine's : what it can see, for each 256 bytes. NULL for nothing

void MARReset(void);
void MARStartFrame(void);                                                           // The next MARBuild() is its first
int MARBuild(bool *isInterrupt);                                                    // A line's DMA, and how long it took. isInterrupt : the next zone wants one
void MARStartLine(bool isPicture);                                                  // Show what was built, or nothing
void MARWrite(int reg,uint8_t d,int at);                                            // 0x20 up. at : clocks since the line began
