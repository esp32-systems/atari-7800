// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      main.c
//      Purpose :   Atari 7800 and 2600 emulator
//      Date :      26th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Options, on the PC :
//
//          -start <file>       A cartridge (.a26, .bin, .a78, or a .zip with one in it) on the storage
//          -load <file>        One from the PC
//          -region <r>         auto, ntsc, pal or secam
//          -shape <n>          Across : 0 sharp, 1 a television's, 2 all the width
//          -left, -right <p>   What is plugged in : auto, joystick, paddles, keypad, driving, gun or trackball
//          -switches <n>       Add up : 1 black and white (a 7800's pause), 2 left difficulty A, 4 right difficulty A
//          -norom              Don't start through the 7800's own ROM, if it is there
//          -speed <n>          Run at n times the speed, 1-16 ; 0 is flat out
//          -frames <n>         Run for n frames, then close
//          -press <buttons>    Hold buttons from given frames : see input.c
//          -screenshot <file>  Save the display (a PPM file on the PC) when it closes
//          -report             Say what the cartridge was, and what it did, when it closes
//          -dump <file>        Save the 64K that the processor sees when it closes
//          -samples <file>     Save the sound : 16 bits, two channels, 48000Hz
//          -debug              Start stopped, in the debugger (Scroll Lock)
//

#include "atari7800.h"
#include "atari_module.h"
#include "control_module.h"
#include "network_module.h"
#include "input.h"
#include "menu.h"
#ifdef CPU_DEBUGGER
#include "c65_debugger.h"
#endif
#include <string.h>
#include <strings.h>
#include <stdlib.h>

#define FLAT_OUT_US     (14000)
#define REPORT_FRAMES   (500)
#define MOST_LOADED     (4 * 1024 * 1024)

static int speed = -1;
static FILE *samples = NULL;                                                        // -samples
static uint32_t framesWanted = 0;
static const char *pictureFile = NULL,*dumpFile = NULL;
static bool isReporting = false;
static const char *loadFile = NULL,*startFile = NULL;

static void _Options(void) {
    for (int i = 0;i < COMArgumentCount();i++) {
        const char *option = COMArgument(i),*value = COMArgument(i + 1);
        #ifdef CPU_DEBUGGER
        if (strcmp(option,"-debug") == 0) DBGStartStopped();
        #endif
        if (strcmp(option,"-norom") == 0) MCHSetStart(false);
        if (strcmp(option,"-report") == 0) isReporting = true;
        if (value == NULL) continue;
        if (strcmp(option,"-shape") == 0 && atoi(value) >= 0 && atoi(value) < VID_SHAPES) VIDSetShape(atoi(value));
        if (strcmp(option,"-switches") == 0) PADSetSwitches(atoi(value) & 7);
        if (strcmp(option,"-region") == 0) {
            static const char *const names[REGIONS + 1] = { "ntsc","pal","secam","auto" };
            for (int r = 0;r <= REGIONS;r++) if (strcasecmp(value,names[r]) == 0) MCHSetRegion(r);
        }
        if (strcmp(option,"-left") == 0 || strcmp(option,"-right") == 0)
            for (int p = 0;p <= PORTS;p++) if (strncasecmp(value,PADPortName(p),strlen(value)) == 0) { PADSetPort(option[1] == 'r',p);break; }
        if (strcmp(option,"-speed") == 0) speed = atoi(value);
        if (strcmp(option,"-frames") == 0) framesWanted = atoi(value);
        if (strcmp(option,"-screenshot") == 0) pictureFile = value;
        if (strcmp(option,"-dump") == 0) dumpFile = value;
        if (strcmp(option,"-press") == 0 && !INPSetPresses(value)) LOG("-press %s makes no sense",value);
        if (strcmp(option,"-load") == 0) loadFile = value;
        if (strcmp(option,"-start") == 0) startFile = value;
        if (strcmp(option,"-samples") == 0) samples = fopen(value,"wb");
    }
}

/**
 * @brief      -load : a cartridge from the PC.
 */
static bool _Load(void) {
    FILE *f = fopen(loadFile,"rb");
    uint8_t *data = (f == NULL) ? NULL : malloc(MOST_LOADED);
    const int size = (data == NULL) ? 0 : (int)fread(data,1,MOST_LOADED,f);
    if (f != NULL) fclose(f);
    if (size == 0) { free(data);LOG("%s can't be loaded",loadFile);return false; }
    const char *name = strrchr(loadFile,'/');
    char where[FS_MAXFILENAMESIZE+1];
    snprintf(where,sizeof(where),"/%s",(name == NULL) ? loadFile : name + 1);
    const bool ok = CARInsertData(where,data,size);
    free(data);
    return ok;
}

static bool _SavePicture(void) {
    FILE *f = fopen(pictureFile,"wb");
    if (f == NULL) { LOG("Can't write %s",pictureFile);return false; }
    VIDRedraw();MCHRunFrame(true);
    fprintf(f,"P6\n%d %d\n255\n",DSP_WIDTH,DSP_HEIGHT);
    const uint8_t *p = DSPGetFrameBuffer();
    for (int i = 0;i < DSP_WIDTH * DSP_HEIGHT;i++,p += 3) { fputc(p[2],f);fputc(p[1],f);fputc(p[0],f); }
    return fclose(f) == 0;
}

static bool _SaveMemory(void) {
    FILE *f = fopen(dumpFile,"wb");
    if (f == NULL) { LOG("Can't write %s",dumpFile);return false; }
    for (int a = 0;a < 0x10000;a++) fputc(MCHPeek(a),f);
    return fclose(f) == 0;
}

/**
 * @brief      -report : a line that a script can read, for running many of them.
 */
static void _Report(void) {
    uint8_t *colours = calloc(0x1000000 / 8,1);                                     // A bit for each there could be. (2M : too much for a static.)
    if (colours == NULL) return;
    const uint8_t *p = DSPGetFrameBuffer();
    int count = 0,first = -1,last = -1;
    for (int y = 0;y < DSP_HEIGHT;y++) for (int x = 0;x < DSP_WIDTH;x += 2) {
        const uint8_t *q = p + y * DSP_STRIDE + x * 3;
        const int c = q[0] | (q[1] << 8) | (q[2] << 16);
        if (c != 0) { if (first < 0) first = y / 3;last = y / 3; }
        if (!(colours[c >> 3] & (1 << (c & 7)))) { colours[c >> 3] |= 1 << (c & 7);count++; }
    }
    const MCHSTATISTICS *s = MCHGetStatistics();
    printf("report : %s : board %s : lines %d : odd %d : colours %d : rows %d to %d : pc %04X%s : ports %s, %s\n",MCHName(),CARBoard(),s->lines,(int)s->odd,count,first,last,c65.pc,
           c65.isJammed ? " jammed" : "",PADPortName(PADPort(0)),PADPortName(PADPort(1)));
    free(colours);
}

static void _SaveSamples(void) {                                                    // -samples : a frame's
    static int16_t buffer[2 * 2048];
    for (int count = 1;count > 0;) { count = AUDTake(buffer,2048);fwrite(buffer,4,count,samples); }
}

int MAINPROGRAM(void) {
    STGInitialise();
    DSPInitialise();
    HIDInitialise();
    SNDInitialise();
    NETInitialise();
    if (!AUDInitialise(SNDGetSampleFrequency()) || !MCHInitialise()) { LOG("Not enough memory");return 1; }     // (The machine writes to the sound as it starts.)
    INPInitialise();
    #ifdef CPU_DEBUGGER
    DBGSetIdle(CTLUpdate);
    #endif
    SETSetVolume(SETGetVolume());
    SETLoad();
    _Options();
    if (samples == NULL) SNDSetSource(AUDFill);
    if (loadFile != NULL && !_Load()) { LOG("Can't be used : %s : %s",CARProblem(),loadFile);return 1; }
    if (startFile != NULL && !CARInsert(startFile)) { LOG("Can't be started : %s : %s",CARProblem(),startFile);if (framesWanted != 0) return 1; }
    MCHPower();
    if (!cartridge.isIn && framesWanted == 0) MENChooseCartridge();
    if (speed >= 0) MCHSetSpeed(speed);
    LOG("%s, board %s, %s and %s",MCHName(),CARBoard(),PADPortName(PADPort(0)),PADPortName(PADPort(1)));
    MCHSTATISTICS *s = MCHGetStatistics(),last = *s;
    while (COMAppRunning()) {
        const uint64_t from = COMClockMicroseconds();
        bool enough = false;
        CTLUpdate();
        if (CTLHasNewCartridge()) MENClose();
        if (MENUpdate()) { COMUpdate();continue; }
        INPUpdate();
        while (MCHUpdate()) {
            INPFrame(s->frames);
            if (samples != NULL) _SaveSamples();
            enough = framesWanted != 0 && s->frames >= framesWanted;
            if (s->frames % REPORT_FRAMES == 0 && framesWanted == 0) {
                LOG("%d%% busy, %d of %d drawn, %dus out of step",
                    (int)((s->busy - last.busy) * 100 / ((uint64_t)REPORT_FRAMES * MCHFrameTime())),
                    (int)(s->drawn - last.drawn),REPORT_FRAMES,s->outOfStep);
                last = *s;
            }
            if (enough || MCHGetSpeed() != 0 || COMClockMicroseconds() - from >= FLAT_OUT_US) break;
        }
        if (enough) break;
        COMUpdate();
    }
    if (samples != NULL) fclose(samples);
    if (isReporting) { VIDRedraw();MCHRunFrame(true);_Report(); }
    if (pictureFile != NULL && !_SavePicture()) return 1;
    if (dumpFile != NULL && !_SaveMemory()) return 1;
    return 0;
}
