// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      input.c
//      Purpose :   Keys for the emulator itself, gamepads, and starting cartridges
//      Date :      26th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Ctrl-Escape     Turn it off and on
//      Ctrl-F12        Flat out (turbo)
//      F3              Black and white, or a 7800's pause
//      F5, F6          The left and right difficulty switches
//
//      Select is Tab, and Reset is Return : they are in atari_pads.c with the joysticks' keys. A gamepad's View is Select and Menu is Reset. Its bottom
//      or right button is the 7800's right one (the 2600 has only one, and it is any of them). The mouse is a paddle, a driving controller or the gun.
//
//      -press is for tests : "60:s 70:- 100:ra/l" holds player 1's Reset from frame 60 to 70, then right and the button from frame 100,
//      when player 2 has left. The letters are a b t (select) s (reset) u d l r, 0 to 9 * # on a keypad, < = > for a paddle's left, middle and right, and
//      @100,60 to point the gun, which a pulls.
//

#include <stdlib.h>
#include <string.h>
#include "atari7800.h"
#include "atari_module.h"
#include "usb_keycodes.h"
#include "input.h"
#include "menu.h"
#ifdef CPU_DEBUGGER
#include "c65_debugger.h"
#endif

#define CTRL            (0x11)                                                      // Either
#define DEAD            (64)                                                        // A stick this near its middle is there

static volatile bool powerWanted = false,turboWanted = false;
static volatile int switchesWanted = 0;                                             // Those to be changed over
static const char *presses = NULL;                                                  // What is left of -press

static void _KeyChanged(uint8_t code,uint8_t modifiers,bool isDown) {               // (This is in the keyboard's task.)
    if (!isDown || MENKey(code)) return;
    #ifdef CPU_DEBUGGER
    DBGKeyPressed(code);
    #endif
    if (code == KEY_ESC && (modifiers & CTRL)) powerWanted = true;
    if (code == KEY_F3) switchesWanted ^= SWITCH_GREY;
    if (code == KEY_F5) switchesWanted ^= SWITCH_LEFT;
    if (code == KEY_F6) switchesWanted ^= SWITCH_RIGHT;
    if (code == KEY_F12 && (modifiers & CTRL)) turboWanted = true;
}

void INPInitialise(void) { KBDSetKeyHandler(_KeyChanged); }

bool INPStartFile(const char *name) {
    if (!CARInsert(name)) return false;
    SETChangeConsole();
    MCHPower();
    return true;
}

static const char keypad[] = "123456789*0#";
#define LETTERS         "abtsudlr0123456789*#<=>/-@,"
static const char letters[] = "abtsudlr";                                           // PAD_xxx, from bit 0

bool INPSetPresses(const char *text) {
    for (const char *p = text;*p != '\0';) {
        if (strtol(p,(char **)&p,10) < 0 || *p++ != ':') return false;
        p += strspn(p,LETTERS);
        if (*p != '\0' && *p++ != ' ') return false;
    }
    presses = text;
    return true;
}

void INPFrame(uint32_t frame) {
    while (presses != NULL && *presses != '\0') {
        char *p;
        if (frame < strtoul(presses,&p,10)) return;
        uint8_t held[PAD_PLAYERS] = { 0 };
        uint16_t keys[PAD_PLAYERS] = { 0 };
        int n = 0;
        for (p++;*p != '\0' && *p != ' ';p++) {
            if (*p == '/' && n < PAD_PLAYERS - 1) n++;
            if (*p == '@') {
                char *next;
                const int x = strtol(p + 1,&next,10);
                if (*next == ',') { PADAim(x,strtol(next + 1,&next,10),false);p = next - 1;continue; }
            }
            const char *letter = strchr(letters,*p);
            if (letter != NULL) held[n] |= 1 << (letter - letters);
            if ((letter = strchr(keypad,*p)) != NULL) keys[n] |= 1 << (letter - keypad);
            if (*p >= '<' && *p <= '>') PADTurn(n,(*p - '<') * 50);
        }
        for (int i = 0;i < PAD_PLAYERS;i++) PADHold(i,held[i]);
        PADHoldKeypad(0,keys[0]);PADHoldKeypad(1,keys[1]);
        presses = (*p == ' ') ? p + 1 : p;
    }
}

/**
 * @brief      The mouse : its movement for a paddle or a wheel, and on the display for the gun, whose trigger is any of its buttons.
 */
static void _Mouse(void) {
    static int lastX = 0,lastY = 0,pointX = DSP_WIDTH / 2,pointY = DSP_HEIGHT / 2;
    static bool isKnown = false;
    int32_t px,py,buttons,movedX = 0,movedY = 0;
    int x,y,column,row;
    HIDGetMouseStatus(&px,&py,&buttons);
    if (HIDGetMouseMovement(&movedX,&movedY)) {
        if (isKnown) {
            pointX += movedX - lastX;pointY += movedY - lastY;
            PADMouse(movedX - lastX,movedY - lastY,buttons);
        }
        lastX = movedX;lastY = movedY;isKnown = true;
        pointX = (pointX < 0) ? 0 : (pointX >= DSP_WIDTH) ? DSP_WIDTH - 1 : pointX;
        pointY = (pointY < 0) ? 0 : (pointY >= DSP_HEIGHT) ? DSP_HEIGHT - 1 : pointY;
    }
    if (HIDGetPointer(&x,&y)) { pointX = x;pointY = y; } else if (!isKnown) return;
    if (!PADIsGunUsed()) return;
    static int aimedX,aimedY,aimedButtons;
    if (pointX == aimedX && pointY == aimedY && buttons == aimedButtons) return;    // (A stick can point it too.)
    aimedX = pointX;aimedY = pointY;aimedButtons = buttons;
    if (!VIDWhere(pointX,pointY,&column,&row)) column = row = -1;                   // (Off it : games that want that see no light.)
    PADAim(column,row,buttons != 0);
}

void INPUpdate(void) {
    static int speed = 1;                                                           // Before turbo
    for (int i = 0;i < PAD_PLAYERS;i++) {
        const HIDGAMEPAD *p = HIDReadGamepad(i);
        uint8_t bits = 0;
        int lx = 0,ly = 0;
        if (p != NULL && p->connected) {
            const int x = (p->dx != 0) ? p->dx * 128 : p->lx,y = (p->dy != 0) ? p->dy * 128 : p->ly;
            lx = p->lx;ly = p->ly;
            const bool isStick = PADPort(i >> 1) == PORT_PADDLES && p->dx == 0;     // (A paddle goes to where the stick is, not on and on.)
            bits = ((x < -DEAD && !isStick) ? PAD_LEFT : 0) | ((x > DEAD && !isStick) ? PAD_RIGHT : 0) | ((y < -DEAD) ? PAD_UP : 0) | ((y > DEAD) ? PAD_DOWN : 0) |
                   ((p->buttons & (HIDPAD_X | HIDPAD_Y)) ? PAD_A : 0) | ((p->buttons & (HIDPAD_A | HIDPAD_B)) ? (MCHSystem() == SYSTEM_7800 ? PAD_B : PAD_A) : 0) |
                   ((p->buttons & HIDPAD_VIEW) ? PAD_SELECT : 0) | ((p->buttons & HIDPAD_MENU) ? PAD_RESET : 0);
        }
        PADSetGamepad(i,bits,lx,ly);
    }
    if (turboWanted) { turboWanted = false;if (MCHGetSpeed() != 0) { speed = MCHGetSpeed();MCHSetSpeed(0); } else MCHSetSpeed(speed); }
    if (switchesWanted != 0) { PADSetSwitches(PADGetSwitches() ^ switchesWanted);switchesWanted = 0; }
    _Mouse();
    if (powerWanted) { powerWanted = false;MCHPower(); }
}
