// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      tia_palette.c
//      Purpose :   The TIA's colours, and MARIA's
//      Date :      28th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      A colour is a hue in its top 4 bits, and a brightness. The hues are steps round the colour carrier's circle : NTSC's go once round it
//      nearly, from the burst (gold). A PAL MARIA's are the same ones, one later. A PAL TIA's go both ways from there, one for the even ones and one for the odd. SECAM's TIA
//      has only 8 colours, by the brightness. They are worked out here as a television does it. Every one
//      showed them a little differently, and there was a control for it at the back of the console.
//

#include <math.h>
#include "tia_module.h"

#define SATURATION      (0.26f)                                                    // Of the darkest. Bright ones have less.

static uint8_t _Byte(float v) { return (v < 0.0f) ? 0 : (v > 1.0f) ? 255 : (uint8_t)(v * 255.0f + 0.5f); }

/**
 * @brief      The angle of a hue, in degrees, or -1 for grey. 180 is the burst, 90 is red and 0 is blue
 */
static float _Angle(int kind,int hue) {
    if (kind == TIA_PAL) return (hue < 2 || hue > 13) ? -1.0f : (hue & 1) ? 195.0f + (hue - 3) * 15.5f : 143.0f - (hue - 2) * 11.75f;
    static const int16_t ntsc[16] = { -1,167,132,116,103,70,33,358,338,324,304,269,241,219,177,143 }; // (The steps weren't all the same.)
    return (kind != TIA_MARIAPAL || hue == 0) ? ntsc[hue] : ntsc[(hue == 1 || hue == 15) ? 14 : hue - 1];
}

void TIAMakePalette(int kind,uint8_t colours[256][3]) {
    static const float levels[2][8] = { { 0.0f,0.25f,0.42f,0.565f,0.69f,0.784f,0.863f,0.925f },   // Greys, and colours : those aren't as far apart.
                                        { 0.155f,0.271f,0.38f,0.483f,0.573f,0.659f,0.741f,0.82f } };
    static const uint32_t secam[8] = { 0x000000,0x2121FF,0xF03C79,0xFF50FF,0x7FFF00,0x7FFFFF,0xFFFF3F,0xFFFFFF };
    for (int c = 0;c < 256;c++) {
        const int n = (c >> 1) & 7;
        if (kind == TIA_SECAM) { for (int i = 0;i < 3;i++) colours[c][i] = secam[n] >> (16 - i * 8);continue; }
        const float angle = _Angle(kind,c >> 4),*level = levels[angle >= 0.0f],next = (n == 7) ? level[7] + 0.06f : level[n + 1];
        const float y = (c & 1) ? (level[n] + next) / 2 : level[n];               // (Only MARIA has bit 0.)
        const float size = (angle < 0.0f) ? 0.0f : SATURATION - 0.06f * y;
        const float u = size * cosf(angle * 3.14159265f / 180.0f),v = size * sinf(angle * 3.14159265f / 180.0f);
        colours[c][0] = _Byte(y + v / 0.877f);
        colours[c][1] = _Byte(y - 0.395f * u - 0.581f * v);
        colours[c][2] = _Byte(y + u / 0.492f);
    }
}
