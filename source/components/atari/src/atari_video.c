// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      atari_video.c
//      Purpose :   Drawing the picture on the display
//      Date :      28th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      The machine fills in a row and queues it. A task on core 1 makes the display's lines from it. The PC does it at once. A row the
//      same as it was in the last frame isn't drawn. (The queue is from the NES's nes_video.c.)
//
//      240 rows are shown, 3 lines for each, all of the display's height. Across there are 320 pixels, two for each of the 2600's. A television's
//      were a little narrower than they are high : 5 of the display's for every 2 is that. 3 for each is sharper.
//
//      What comes is not pixels, but what they are made from : bits for each of the TIA's objects, or MARIA's cells, and the colours, with where in the line
//      they change. So the work of making pixels is all here, on core 1.
//

#include <string.h>
#include <stdlib.h>
#include <stddef.h>
#include "common_module.h"
#include "display_module.h"
#include "atari_module.h"
#ifndef RUNTIME
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_heap_caps.h"
#endif

#define SCALE           (3)                                                         // Lines for a row
#define STRIP           (48)                                                        // Lines cleared at a time
#define COLOURS         (256)
#define CROSS_COLOUR    (0xFF4040)

static const struct { const char *name;int width; } shapes[VID_SHAPES] = {
    { "Sharp",960 },{ "Television's",800 },{ "All the width",1280 }
};

static volatile bool redraw = true;                                                 // The next frame, all of it
static volatile int wanted = 0;
static int shape = 0;
static MCHLINE *seen;                                                               // What is on the display
static uint32_t colours[COLOURS];                                               // As the display has them : blue, green, red

static void *_Allocate(int size) {
    #ifdef RUNTIME
    return calloc(1,size);
    #else
    return heap_caps_calloc(1,size,MALLOC_CAP_8BIT | MALLOC_CAP_SPIRAM);
    #endif
}

/**
 * @brief      The machine or its region has changed, and so what the numbers of colours are.
 */
void VIDMakeColours(void) {
    static int made = -1;
    uint8_t rgb[COLOURS][3];
    const int kind = (MCHRegion() == REGION_SECAM && MCHSystem() == SYSTEM_2600) ? TIA_SECAM : (MCHRegion() == REGION_NTSC) ? TIA_NTSC : (MCHSystem() == SYSTEM_2600) ? TIA_PAL : TIA_MARIAPAL;
    if (kind == made) return;
    made = kind;
    VIDFlush();
    TIAMakePalette(kind,rgb);
    for (int i = 0;i < COLOURS;i++) colours[i] = (rgb[i][0] << 16) | (rgb[i][1] << 8) | rgb[i][2];
    redraw = true;
}

/**
 * @brief      4 of the display's pixels, in 3 words
 */
#define PACK(to,a,b,c,d)    { (to)[0] = (a) | ((b) << 24);(to)[1] = ((b) >> 8) | ((c) << 16);(to)[2] = ((c) >> 16) | ((d) << 8);(to) += 3; }
#define BETWEEN(a,b)        ((((a) & 0xFEFEFE) >> 1) + (((b) & 0xFEFEFE) >> 1))

// *******************************************************************************************
//
//                                      From chips to pixels
//
// *******************************************************************************************

/**
 * @brief      A TIA line, as the numbers of colours.
 *
 *      Each stretch between changes is done from the back to the front : the background, then what is behind, to what is in front. The playfield and ball are
 *      behind the players, or in front of them if CTRLPF's bit 2 is set. If its bit 1 is, the playfield has the players' colours, one for each half.
 */
static void KEEPINRAM(_Paint)(uint8_t *to,const uint32_t *mask,int from,int until,uint8_t colour) {
    for (int w = from >> 5;w <= (until - 1) >> 5;w++) {
        uint32_t bits = mask[w];
        if (bits == 0) continue;
        if (w == from >> 5) bits &= 0xFFFFFFFFu << (from & 31);
        if (w == (until - 1) >> 5) bits &= 0xFFFFFFFFu >> (31 - ((until - 1) & 31));
        for (uint8_t *p = to + w * 32;bits != 0;bits &= bits - 1) p[__builtin_ctz(bits)] = colour;
    }
}

static void KEEPINRAM(_LineTIA)(const TIALINE *l,uint8_t *out) {
    uint8_t now[4],line[TIA_WIDTH];
    memcpy(now,l->colours,4);
    int control = l->control;
    bool isDark = l->isDark;
    for (int n = 0,x = 0;x < TIA_WIDTH;n++) {
        const int end = (n < l->count) ? l->changes[n].x : TIA_WIDTH;
        if (end > x) {
            memset(line + x,isDark ? 0 : now[TIA_COLOUR_BK],end - x);
            if (!isDark) for (int layer = 0;layer < 3;layer++) {
                const int what = (control & 4) ? (layer + 1) % 3 : layer;           // 0 : the playfield, 1 : player 1, 2 : player 0
                if (what == 0) {
                    const int middle = TIA_WIDTH / 2;
                    if ((control & 6) == 2) {                                       // In two halves
                        if (x < middle) _Paint(line,l->masks[TIA_PF],x,(end < middle) ? end : middle,now[TIA_COLOUR_P0]);
                        if (end > middle) _Paint(line,l->masks[TIA_PF],(x > middle) ? x : middle,end,now[TIA_COLOUR_P1]);
                    } else _Paint(line,l->masks[TIA_PF],x,end,now[TIA_COLOUR_PF]);
                    _Paint(line,l->masks[TIA_BL],x,end,now[TIA_COLOUR_PF]);
                } else {
                    const int p = 2 - what;
                    _Paint(line,l->masks[TIA_M0 + p],x,end,now[TIA_COLOUR_P0 + p]);
                    _Paint(line,l->masks[TIA_P0 + p],x,end,now[TIA_COLOUR_P0 + p]);
                }
            }
            x = end;
        }
        if (n >= l->count) continue;
        const uint8_t v = l->changes[n].value;
        switch (l->changes[n].what) {
            case TIA_CONTROL:   control = v;break;
            case TIA_DARK:      isDark = v;break;
            default:            now[l->changes[n].what] = v;break;
        }
    }
    if (l->isComb) memset(line,0,8);
    for (int i = 0;i < TIA_WIDTH;i++) out[i * 2] = out[i * 2 + 1] = line[i];
}

/**
 * @brief      A MARIA line. How a cell becomes two pixels is CTRL's lowest two bits : 0 is one colour of the cell's palette. 3 is a bit for each pixel, with the
 *             palette's colour 2 or the background, and 2 a bit from the colour and a bit from the palette.
 */
static void KEEPINRAM(_LineMARIA)(const MARLINE *l,uint8_t *out) {
    uint8_t now[32];
    memcpy(now,l->colours,sizeof(now));
    int control = l->control;
    for (int n = 0,x = 0;x < MAR_WIDTH;n++) {
        const int end = (n < l->count) ? l->changes[n].x : MAR_WIDTH;
        const int mode = control & 3;
        if (mode < 2) {
            for (;x < end;x++) out[x] = now[l->cells[x >> 1]];
        } else for (;x < end;x++) {
            const int c = l->cells[x >> 1],half = (x & 1) ? 0 : 1;                  // The left one is the higher bit.
            const int i = (mode == 3) ? (c & 0x1C) | (((c >> half) & 1) << 1) : (c & 0x10) | (((c >> half) & 1) << 1) | ((c >> (2 + half)) & 1);
            out[x] = now[i];
        }
        if (n >= l->count) continue;
        const uint8_t reg = l->changes[n].reg,v = l->changes[n].value;
        if (reg == MAR_CTRL) control = v;
        else if (reg == MAR_BACKGROUND) for (int i = 0;i < 32;i += 4) now[i] = v;
        else now[reg - MAR_BACKGROUND] = v;
    }
    if (control & 0x80) for (int i = 0;i < MAR_WIDTH;i++) out[i] &= 0x0F;           // No colour
}

/**
 * @brief      Pixels, as wide as the shape says.
 */
static void KEEPINRAM(_Widen)(const uint8_t *p,uint32_t *to) {
    if (shape == 0) for (int x = 0;x < MCH_WIDTH;x += 4,p += 4) {
        const uint32_t a = colours[p[0]],b = colours[p[1]],c = colours[p[2]],d = colours[p[3]];
        PACK(to,a,a,a,b);PACK(to,b,b,c,c);PACK(to,c,d,d,d);
    } else if (shape == 1) for (int x = 0;x < MCH_WIDTH;x += 8,p += 8) {
        const uint32_t a = colours[p[0]],b = colours[p[1]],c = colours[p[2]],d = colours[p[3]];
        const uint32_t e = colours[p[4]],f = colours[p[5]],g = colours[p[6]],h = colours[p[7]];
        PACK(to,a,a,BETWEEN(a,b),b);PACK(to,b,c,c,BETWEEN(c,d));PACK(to,d,d,e,e);PACK(to,BETWEEN(e,f),f,f,g);PACK(to,g,BETWEEN(g,h),h,h);
    } else for (int x = 0;x < MCH_WIDTH;x += 4,p += 4) {
        const uint32_t a = colours[p[0]],b = colours[p[1]],c = colours[p[2]],d = colours[p[3]];
        PACK(to,a,a,a,a);PACK(to,b,b,b,b);PACK(to,c,c,c,c);PACK(to,d,d,d,d);
    }
}

/**
 * @brief      The gun's cross : what is between its arms is seen.
 */
static void _Cross(uint8_t *buffer,int left,const MCHLINE *l) {
    const int width = shapes[shape].width,away = abs(l->row - l->crossY);
    for (int x = l->crossX - 5;x <= l->crossX + 5;x++) {
        const int across = abs(x - l->crossX);
        if (x < 0 || x >= MCH_WIDTH || !((away == 0 && across >= 2) || (across == 0 && away >= 2))) continue;
        for (int i = x * width / MCH_WIDTH;i < (x + 1) * width / MCH_WIDTH;i++) {
            uint8_t *p = buffer + (left + i) * DSP_BYTES_PER_PIXEL;
            p[0] = CROSS_COLOUR & 0xFF;p[1] = (CROSS_COLOUR >> 8) & 0xFF;p[2] = CROSS_COLOUR >> 16;
        }
    }
}

/**
 * @brief      How much of it is used
 */
static inline int _Size(const MCHLINE *l) {
    return offsetof(MCHLINE,tia) + ((l->kind == SYSTEM_2600) ? TIA_LINE_SIZE(&l->tia) : (l->kind == SYSTEM_7800) ? MAR_LINE_SIZE(&l->maria) : 0);
}

/**
 * @brief      Draw a row, if it isn't what is there already.
 */
static void KEEPINRAM(_Do)(const MCHLINE *l) {
    static bool all = false;
    if (l->row == 0) { all = redraw;redraw = false;shape = wanted; }
    const int size = _Size(l);
    if (!all && memcmp(&seen[l->row],l,size) == 0) return;
    memcpy(&seen[l->row],l,size);
    uint8_t *buffer = DSPRowBuffer();
    const int width = shapes[shape].width,left = (DSP_WIDTH - width) / 2;
    uint32_t *to = (uint32_t *)(buffer + left * DSP_BYTES_PER_PIXEL);               // (They all start on a word.)
    if (l->kind == SYSTEMS) memset(to,0,width * DSP_BYTES_PER_PIXEL);
    else {
        uint8_t pixels[MCH_WIDTH];
        if (l->kind == SYSTEM_2600) _LineTIA(&l->tia,pixels); else _LineMARIA(&l->maria,pixels);
        _Widen(pixels,to);
    }
    if (l->crossX >= 0) _Cross(buffer,left,l);
    DSPRowOutput(buffer,left * DSP_BYTES_PER_PIXEL,width * DSP_BYTES_PER_PIXEL,l->row * SCALE,SCALE);
}

// *******************************************************************************************
//
//                                          The queue
//
// *******************************************************************************************

#ifdef RUNTIME

static MCHLINE line;
static bool _QueueInitialise(void) { return true; }
MCHLINE *VIDNextLine(void) { return &line; }
void VIDLine(void) { _Do(&line); }
bool VIDReady(void) { return true; }
void VIDFlush(void) { }

#else

#define JOBS            (256)                                                       // More than a frame, and a power of 2
#define WAKE_AT         (8)                                                         // Waking the task costs more than queueing.
#define VIDEO_CORE      (1)
#define VIDEO_PRIORITY  (4)                                                         // Below the sound's and USB's, above the sound processor's

static MCHLINE *jobs;
static uint32_t added = 0,taken = 0;                                                // Ever
static bool sleeping = false;
static TaskHandle_t task = NULL;

#define GET(v)      __atomic_load_n(&(v),__ATOMIC_SEQ_CST)
#define SET(v,n)    __atomic_store_n(&(v),n,__ATOMIC_SEQ_CST)

static void KEEPINRAM(_Task)(void *arg) {
    while (true) {
        while (taken != GET(added)) { _Do(&jobs[taken % JOBS]);SET(taken,taken + 1); }
        SET(sleeping,true);                                                         // None : sleep, unless one came just now
        if (taken == GET(added)) ulTaskNotifyTake(pdTRUE,portMAX_DELAY);
        SET(sleeping,false);
    }
}

static void KEEPINRAM(_Wake)(void) { if (GET(sleeping)) xTaskNotifyGive(task); }

MCHLINE *KEEPINRAM(VIDNextLine)(void) {
    if (added - GET(taken) >= JOBS) { _Wake();while (added - GET(taken) >= JOBS) { } }
    return &jobs[added % JOBS];
}

void KEEPINRAM(VIDLine)(void) {
    const int row = jobs[added % JOBS].row;
    SET(added,added + 1);
    if (row == MCH_ROWS - 1 || added - GET(taken) >= WAKE_AT) _Wake();
}

bool KEEPINRAM(VIDReady)(void) { return GET(taken) == GET(added); }

/**
 * @brief      Wait until everything queued is drawn, as the frame buffer is wanted.
 */
void VIDFlush(void) {
    if (xTaskGetCurrentTaskHandle() == task) return;                                // (It is the drawing that wants it.)
    _Wake();
    while (!VIDReady()) vTaskDelay(1);
}

static bool _QueueInitialise(void) {
    jobs = _Allocate(JOBS * sizeof(MCHLINE));
    if (jobs == NULL) return false;
    xTaskCreatePinnedToCore(_Task,"video",4096,NULL,VIDEO_PRIORITY,&task,VIDEO_CORE);
    DSPSetWait(VIDFlush);
    return true;
}

#endif

bool VIDInitialise(void) {
    seen = _Allocate(MCH_ROWS * sizeof(MCHLINE));
    VIDMakeColours();
    return seen != NULL && _QueueInitialise();
}

void VIDRedraw(void) { redraw = true; }

static void _Clear(void) {
    redraw = true;
    if (DSPGetFrameBuffer() == NULL) return;
    for (int y = 0;y < DSP_HEIGHT;y += STRIP) { DSPFillRect(0,y,DSP_WIDTH,STRIP,0);DSPFlush(y,STRIP); } // (Not all at once : it is a lot for the cache.)
}

int VIDGetShape(void) { return wanted; }
const char *VIDShapeName(int n) { return shapes[n].name; }
void VIDSetShape(int n) { if (n != wanted) { wanted = n;_Clear(); } }

bool VIDWhere(int x,int y,int *column,int *row) {
    const int width = shapes[wanted].width;
    x -= (DSP_WIDTH - width) / 2;y -= (DSP_HEIGHT - MCH_ROWS * SCALE) / 2;
    if (x < 0 || x >= width || y < 0 || y >= MCH_ROWS * SCALE) return false;
    *column = x * MCH_WIDTH / width;*row = y / SCALE;
    return true;
}
