// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      atari_module.h
//      Purpose :   The Atari 7800 and the 2600 : the machine, interface
//      Date :      28th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once

#ifndef RUNTIME
#include "sdkconfig.h"
#endif
#include <stdint.h>
#include <stdbool.h>
#include "cpu6502.h"
#include "tia_module.h"
#include "riot6532_module.h"
#include "maria_module.h"

#define MCH_ROWS        (240)                                                       // Shown, of either
#define MCH_WIDTH       (320)                                                       // Pixels, and a 2600's are two of these
#define MCH_MAX_SPEED   (16)

enum { SYSTEM_2600,SYSTEM_7800,SYSTEMS };                                           // and SYSTEMS is as the cartridge says
enum { REGION_NTSC,REGION_PAL,REGION_SECAM,REGIONS };                               // REGIONS : the same

typedef struct {                                                                    // A row to be drawn
    uint16_t row;
    int16_t crossX,crossY;                                                          // Where the gun points, or crossX is -1
    uint8_t kind;                                                                   // SYSTEM_xxx, or SYSTEMS for a black one
    union { TIALINE tia;MARLINE maria; };
} MCHLINE;

typedef struct {
    uint64_t cycles,busy;                                                           // The processor's, and microseconds
    uint32_t frames,drawn;
    int outOfStep;                                                                  // With the display, microseconds. -1 : not kept
    int lines;                                                                      // In the last frame
    uint32_t odd;                                                                   // Frames that weren't as long as the one before
} MCHSTATISTICS;

//      atari_machine.c
bool MCHInitialise(void);                                                           // false if there isn't enough memory
void MCHPower(void);                                                                // Turn it off, and on
void MCHRunFrame(bool draw);
int64_t MCHClock(void);                                                             // Units of time since it was made
int MCHRate(void);                                                                  // and how many there are in a second
int MCHFrameTime(void);                                                             // Microseconds
uint8_t MCHPeek(uint16_t address);                                                  // As the processor sees it, with no effects
void MCHPoke(uint16_t address,uint8_t data);
int MCHSystem(void);                                                                // What it is : SYSTEM_xxx
int MCHRegion(void);                                                                // REGION_xxx
const char *MCHName(void);                                                          // Both, in words
void MCHSetSystem(int system);                                                      // What is wanted
int MCHGetSystem(void);
void MCHSetRegion(int region);
int MCHGetRegion(void);
void MCHSetStart(int on);                                                           // Start through the 7800's own ROM, if there is one
int MCHGetStart(void);
void MCHSetFrameLength(uint32_t units,int lines);                                   // (From the two machines.) The frame is finished
bool MCHIsShown(void);                                                              // It is to be drawn
uint32_t MCHSoundTime(void);                                                        // In colour clocks
void MCHBecome2600(void);                                                           // The 7800's ROM has chosen to
//      vcs_machine.c, pro_machine.c : the 2600 and the 7800
typedef struct {
    void (*start)(void);                                                            // Power on
    uint8_t (*peek)(uint16_t address);
    void (*poke)(uint16_t address,uint8_t data);
    void (*lines)(int n,char *buffer);                                              // For the debugger
    void (*keep)(void);                                                             // Each frame : times long ago
    int step;                                                                       // Units of time in a cycle
} MACHINE;
extern const MACHINE vcsMachine,proMachine;
bool VCSInitialise(void);
bool PROInitialise(void);
extern bool proHasROM;                                                              // It has its own ROM
//      atari_cartridge.c
typedef struct {
    bool isIn;
    int system,region;                                                              // What it says, or seems, to be for
    bool isRegionKnown;                                                             // Its name or its header says so
    uint8_t *data;                                                                  // The program, with no header
    int size;
    int board;                                                                      // In vcsBoards[], or PRO_xxx's bits
    int ports[2];                                                                   // PORT_xxx
    uint32_t check;                                                                 // CRC-32
    char title[33];
} CARTRIDGE;
extern CARTRIDGE cartridge;
extern uint8_t *cartRAM;                                                            // What the boards can have
#define CART_RAM        (0x20000)
bool CARInitialise(void);
bool CARInsert(const char *name);                                                   // On the storage. Then turn it off and on
bool CARInsertData(const char *name,const uint8_t *data,int size);
const char *CARWhere(void);                                                         // Its name, or ""
const char *CARProblem(void);                                                       // Why it couldn't be
const char *CARBoard(void);                                                         // What board it is
uint8_t *CARReadROM(const char *const names[],int *size);                           // The first of these in /roms/atari-7800, or NULL
//      atari_run.c
bool MCHUpdate(void);                                                               // Run a frame, if it is time for one
void MCHSetSpeed(int times);                                                        // 0 is flat out
int MCHGetSpeed(void);
void MCHPause(bool on);
bool MCHIsPaused(void);
void MCHRunFrames(uint32_t frames);                                                 // Then pause
uint32_t MCHFramesLeft(void);
void MCHDrawNextFrame(void);
MCHSTATISTICS *MCHGetStatistics(void);
//      atari_video.c
#define VID_SHAPES      (3)
void VIDMakeColours(void);                                                          // The machine or its region has changed
bool VIDInitialise(void);
bool VIDReady(void);                                                                // The last frame has all been drawn
void VIDFlush(void);                                                                // Wait until it has
void VIDRedraw(void);                                                               // All of the next
MCHLINE *VIDNextLine(void);                                                         // Fill this,
void VIDLine(void);                                                                 // then send it
void VIDSetShape(int shape);                                                        // How wide a pixel is
int VIDGetShape(void);
const char *VIDShapeName(int shape);
bool VIDWhere(int x,int y,int *column,int *row);                                    // What is at a place on the display
//      atari_sound.c
#define AUD_POKEY1      (0x40)                                                      // Registers of chips in a cartridge, for AUDWrite()
#define AUD_POKEY2      (0x50)
#define AUD_CHIPS       (0x60)                                                      // Which there are : bits 0 and 1
#define AUD_DPC         (0x61)                                                      // A cartridge's own level, 0 to 15
bool AUDInitialise(int sampleRate);
void AUDReset(uint32_t now);                                                        // Times are colour clocks
void AUDWrite(int reg,uint8_t data,uint32_t now);                                   // A register of the TIA's, or AUD_xxx
void AUDAdvance(uint32_t now);                                                      // It can go as far as this
void AUDCatchUp(void);                                                              // Wait until it has
void AUDFill(int16_t *stereo,int frames);
int AUDTake(int16_t *stereo,int most);                                              // All there is, for -samples
void AUDMute(bool isOn);                                                            // Make nothing (while it is finding out about a cartridge)
//      atari_pads.c
enum { PAD_A = 1,PAD_B = 2,PAD_SELECT = 4,PAD_RESET = 8,PAD_UP = 16,PAD_DOWN = 32,PAD_LEFT = 64,PAD_RIGHT = 128 };
enum { PORT_NOTHING,PORT_JOYSTICK,PORT_PADDLES,PORT_KEYPAD,PORT_DRIVING,PORT_GUN,PORT_TRACKBALL,PORTS }; // and PORTS is as the cartridge says
enum { SWITCH_GREY = 1,SWITCH_LEFT = 2,SWITCH_RIGHT = 4 };                          // Black and white (a 7800's pause), and difficulty A
#define PAD_LAYOUTS     (3)
#define PAD_PLAYERS     (4)
void PADReset(void);
void PADUpdate(void);                                                               // Once a frame
uint8_t PADDirections(void);                                                        // What is on SWCHA
uint8_t PADSwitches(void);                                                          // and on SWCHB
bool PADFire(int port,uint8_t rows);                                                // INPT4 and 5 : is it pressed ? rows is SWCHA as written
bool PADPot(int n,uint32_t clocks,bool isDumped,uint8_t rows);                      // INPT0 to 3 : clocks since they were let go
void PADSetGamepad(int n,uint8_t buttons,int x,int y);                              // From a gamepad : PAD_xxx, and its stick, -128 to 127
void PADHold(int n,uint8_t buttons);                                                // From control.py, and -press
void PADHoldKeypad(int n,uint16_t keys);                                            // The same. Bit 0 is 1, bit 9 *, 10 0 and 11 #
void PADTurn(int n,int percent);                                                    // A paddle, 0 to 100 from the left. -1 : not held there
void PADSetKeys(int layout);                                                        // Whose the keys are
int PADGetKeys(void);
const char *PADKeysName(int layout);
void PADSetPort(int port,int kind);                                                 // What is wanted
int PADGetPort(int port);
int PADPort(int port);                                                              // and what it is
const char *PADPortName(int kind);
void PADSetSwitches(int switches);
int PADGetSwitches(void);
void PADMouse(int dx,int dy,int buttons);
void PADAim(int x,int y,bool isPulled);                                             // The gun : a pixel of 320 by 240, or x is -1
bool PADIsGunUsed(void);
void PADCross(int16_t *x,int16_t *y);
