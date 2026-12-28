// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      tia_module.h
//      Purpose :   The TIA : the 2600's picture, sound and pots, interface
//      Date :      28th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      A time is a number of colour clocks (3.58MHz), in 32 bits, that goes round. A line is 228 : 68 blank, then 160 pixels.
//      The processor's write is given with the time that its cycle ends, and a read the same.
//

#pragma once

#include <stdint.h>
#include <stdbool.h>

#define TIA_LINE        (228)                                                       // Clocks
#define TIA_BLANK       (68)                                                        // of which this many are before the picture
#define TIA_WIDTH       (160)
#define TIA_WORDS       (TIA_WIDTH / 32)

enum { TIA_P0,TIA_P1,TIA_M0,TIA_M1,TIA_BL,TIA_PF,TIA_OBJECTS };                     // What can be seen
enum { TIA_COLOUR_P0,TIA_COLOUR_P1,TIA_COLOUR_PF,TIA_COLOUR_BK,TIA_CONTROL,TIA_DARK }; // What can change in a line

enum {                                                                              // Registers, written
    VSYNC,VBLANK,WSYNC,RSYNC,NUSIZ0,NUSIZ1,COLUP0,COLUP1,COLUPF,COLUBK,CTRLPF,REFP0,REFP1,PF0,PF1,PF2,
    RESP0,RESP1,RESM0,RESM1,RESBL,AUDC0,AUDC1,AUDF0,AUDF1,AUDV0,AUDV1,GRP0,GRP1,ENAM0,ENAM1,ENABL,
    HMP0,HMP1,HMM0,HMM1,HMBL,VDELP0,VDELP1,VDELBL,RESMP0,RESMP1,HMOVE,HMCLR,CXCLR
};

//
//      A line of the picture : a bit for each pixel of each object (the first pixel is bit 0), and the colours, with what changes in the line.
//
#define TIA_CHANGES     (40)
typedef struct {
    uint32_t masks[TIA_OBJECTS][TIA_WORDS];
    uint8_t colours[4];                                                             // As the line begins, TIA_COLOUR_xxx
    uint8_t control;                                                                // CTRLPF's bits 1 and 2
    bool isDark;                                                                    // VBLANK is on
    bool isComb;                                                                    // Its first 8 pixels are black, as HMOVE made the blank longer
    uint8_t count;
    struct { uint8_t x,what,value; } changes[TIA_CHANGES];
} TIALINE;

#define TIA_LINE_SIZE(l)    ((int)offsetof(TIALINE,changes) + (l)->count * 3)       // What of it is used

typedef struct {
    uint32_t at;                                                                    // It is worked out as far as this
    int16_t counter;                                                                // 0 to 159 : where it is in its own line
    int16_t scan;                                                                   // Clocks since its first pixel, if above 0. TIA_NO_SCAN : it isn't being drawn
    const int16_t *copies;                                                          // Where in the counter each copy of it starts, then -1
    int8_t start;                                                                   // What scan is when it does
    uint8_t length;                                                                 // How many pixels it has
    uint32_t bits;                                                                  // Which are lit
    uint8_t motion;                                                                 // HMxx, as the number of clocks it adds
    bool isMoving;
    uint32_t *mask;                                                                 // In the line being drawn
} TIAOBJECT;

typedef struct {
    uint32_t lineAt;                                                                // When this line began
    int row;                                                                        // Lines since the last VSYNC ended
    TIAOBJECT objects[TIA_PF];
    uint32_t moveAt;                                                                // When the HMOVE that is happening began
    bool isMovePending;                                                             // One that starts in the next line,
    uint32_t pendingAt;                                                             // at this time
    uint8_t reg[0x40];                                                              // As written
    uint8_t shown[2],kept[2];                                                       // GRP0, GRP1 : the new and the old, for VDELPx
    bool ballNew,ballKept;
    int scale[2];                                                                   // A player's pixels are 1 << this wide
    int pfDone;                                                                     // The playfield is drawn as far as this pixel
    bool isReflected;                                                               // It is, for this half
    uint32_t pfBits;                                                                // PF0, PF1, PF2 : the first pixel is bit 0
    uint32_t hits;                                                                  // The 15 collisions
    int hitsDone;                                                                   // Pixels of this line that they have been looked for in
    bool isDark,isVSync;
    TIALINE *line;                                                                  // Where the picture goes
    uint32_t dumpAt;                                                                // When the pots began to charge
    bool isDumped;                                                                  // They are held at 0
    bool latched[2];                                                                // INPT4 and 5 : pressed since VBLANK's bit 6 was set
} TIA;
extern TIA tia;

void TIAReset(uint32_t now);
void TIAWrite(int reg,uint8_t d,uint32_t now);                                      // now is when the processor's cycle ends
uint8_t TIACollisions(int reg,uint32_t now);                                        // Bits 7 and 6 of registers 0 to 7
void TIARun(uint32_t now);                                                          // Finish the lines before now
bool TIAButton(int n,bool isPressed);                                               // INPT4 and 5's bit 7, with its latch : true if it is up

//      These the machine must have.
TIALINE *TIANextLine(void);                                                         // Where the next line goes
void TIAShowLine(int row);                                                          // tia.line is finished
void TIASync(bool isOn,uint32_t now);                                               // VSYNC was changed
void TIASoundWrite(int reg,uint8_t d,uint32_t now);                                 // AUDC0 to AUDV1

//
//      The sound, which is apart so that the board's other core can have it. It steps twice a line, so every 114 clocks.
//
#define TIA_SOUND_STEP      (114)
#define TIA_SOUND_MOST      (15)
void TISReset(void);
void TISWrite(int reg,uint8_t d);                                                   // AUDC0 to AUDV1
void TISStep(void);
extern int tisLevel;                                                                // Of the two, 0 to 1024

//      The colours : 128 of each, as red, green and blue
enum { TIA_NTSC,TIA_PAL,TIA_SECAM,TIA_MARIAPAL };                                  // (Only in PAL has MARIA hues of its own.)
void TIAMakePalette(int kind,uint8_t colours[256][3]);                              // By the number written. Bit 0 isn't used by a TIA, but is by MARIA
