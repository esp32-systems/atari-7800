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
//      in 15, from the burst (gold), and PAL's go both ways from there, one for the even ones and one for the odd. SECAM's TIA
//      has only 8 colours, by the brightness. They are worked out here as a television does it. Every one
//      showed them a little differently, and there was a control for it at the back of the console.
//

#include <math.h>
#include "tia_module.h"

#define SATURATION      (0.27f)

static uint8_t _Byte(float v) { return (v < 0.0f) ? 0 : (v > 1.0f) ? 255 : (uint8_t)(v * 255.0f + 0.5f); }

/**
 * @brief      The angle of a hue, in degrees, or -1 for grey. 180 is the burst, 90 is red and 0 is blue
 */
static float _Angle(int kind,int hue) {
    if (kind == TIA_PAL) return (hue < 2 || hue > 13) ? -1.0f : (hue & 1) ? 195.0f + (hue - 3) * 15.5f : 143.0f - (hue - 2) * 11.75f;
    return (hue == 0) ? -1.0f : 540.0f - (hue - 1) * 25.7f;
}

void TIAMakePalette(int kind,uint8_t colours[256][3]) {
    static const float levels[8] = { 0.0f,0.29f,0.435f,0.557f,0.667f,0.753f,0.839f,0.925f };
    static const uint32_t secam[8] = { 0x000000,0x2121FF,0xF03C79,0xFF50FF,0x7FFF00,0x7FFFFF,0xFFFF3F,0xFFFFFF };
    for (int c = 0;c < 256;c++) {
        const int n = (c >> 1) & 7;
        if (kind == TIA_SECAM) { for (int i = 0;i < 3;i++) colours[c][i] = secam[n] >> (16 - i * 8);continue; }
        const float angle = _Angle(kind,c >> 4),next = (n == 7) ? 1.0f : levels[n + 1];
        const float y = (c & 1) ? (levels[n] + next) / 2 : levels[n];               // (Only MARIA has bit 0.)
        const float size = (angle < 0.0f) ? 0.0f : SATURATION,lift = (angle < 0.0f || y >= 0.2f) ? y : 0.2f * (0.6f + y * 2); // The darkest colours aren't black.
        const float u = size * cosf(angle * 3.14159265f / 180.0f),v = size * sinf(angle * 3.14159265f / 180.0f);
        colours[c][0] = _Byte(lift + v / 0.877f);
        colours[c][1] = _Byte(lift - 0.395f * u - 0.581f * v);
        colours[c][2] = _Byte(lift + u / 0.492f);
    }
}
