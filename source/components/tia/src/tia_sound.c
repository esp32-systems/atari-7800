// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      tia_sound.c
//      Purpose :   The TIA's sound
//      Date :      28th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Two channels, each the same. It is clocked twice a line, and AUDF divides that by 1 to 32. What is left moves two shift
//      registers, one of 5 bits and one of 4. AUDC says what goes in at their ends, and whether the second one moves
//      at all this time :
//
//          Bits 0,1    0, 1 : it always moves. 2 : twice in the first's 31 steps, 13 and 18 apart. 3 : when the first's last bit is 1
//          Bits 2,3    0 : a noise 15 long. 1 : it goes up and down. 2 : the first's last bit. 3 : 3 up and 3 down
//
//      With AUDC at 8 the two are joined, in a noise 511 long. At 0 (and 11) it is always up, and AUDV alone is what is heard.
//      What the last bit of the second one is, AUDV is multiplied by. (From the chip's schematics, as others have explained them.)
//

#include <string.h>
#include "common_module.h"
#include "tia_module.h"

typedef struct {
    uint8_t control,divider,volume;
    uint8_t count;                                                                  // Of the divider
    uint8_t first,second;                                                           // The shift registers
} VOICE;

static VOICE voices[2];
int tisLevel = 0;

static void KEEPINRAM(_Level)(void) {
    tisLevel = (((voices[0].second & 1) ? voices[0].volume : 0) + ((voices[1].second & 1) ? voices[1].volume : 0)) * 1024 / (2 * TIA_SOUND_MOST);
}

void TISReset(void) { memset(voices,0,sizeof(voices));_Level(); }

void KEEPINRAM(TISWrite)(int reg,uint8_t d) {
    VOICE *v = &voices[(reg - AUDC0) & 1];
    if (reg <= AUDC1) v->control = d & 15; else if (reg <= AUDF1) v->divider = d & 31; else v->volume = d & 15;
    _Level();
}

static void KEEPINRAM(_Move)(VOICE *v) {
    const int moves = v->control & 3,shape = v->control >> 2;
    const uint8_t a = v->first,b = v->second;
    const int last = a & 1;                                                         // Of the first
    const bool isMoving = (moves < 2) || (moves == 2 && (a & 0x1E) == 0x02) || (moves == 3 && last);
    int in;                                                                         // What goes in the first
    if (moves != 0) in = (((a >> 2) ^ a) & 1) | (a == 0);
    else if (shape == 0) in = 1;
    else in = ((a ^ b) & 1) | (a == 0 && b == 10);                                  // The two are one, of 9 bits.
    int up;                                                                         // and in the second (which keeps its bits the other way up)
    switch (shape) {
        case 0:     up = (((b >> 1) ^ b) & 1) && b != 10 && moves != 0;break;
        case 1:     up = !(b & 8);break;
        case 2:     up = !last;break;
        default:    up = !(b & 2) && (b & 14) != 0;break;
    }
    v->first = (a >> 1) | (in << 4);
    if (isMoving) v->second = (~(b >> 1) & 7) | (up << 3);
}

void KEEPINRAM(TISStep)(void) {
    for (int i = 0;i < 2;i++) {
        VOICE *v = &voices[i];
        if (v->count == v->divider) { v->count = 0;_Move(v); } else v->count = (v->count + 1) & 31;
    }
    _Level();
}
