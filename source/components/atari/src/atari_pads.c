// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      atari_pads.c
//      Purpose :   What is plugged into the two ports, and the console's switches
//      Date :      28th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Each port has four lines for a stick (SWCHA, a bit is 0 if it is pushed), a button (INPT4 or 5, 0 if pressed), and two pots (INPT0 to 3).
//
//          Joystick        A 7800's has two buttons, which also come on the pots' lines : the right one on the first, the left on the second
//          Paddles         Two to a port. A pot charges a capacitor, and the time that it takes to get to 1 is where it is. Their buttons
//                          are the stick's right and left
//          Keypad          SWCHA is written with a 0 for the row to look at, and the columns are the two pots and the button, 0 if pressed
//          Driving         It goes round and round. Two of the stick's lines count, 0 1 3 2, 16 times in a turn
//          Trackball       The stick's lines again : for each way, which way it is going and a bit that changes as it moves
//          Gun             Its trigger is the stick's "up", and the button is what it sees
//

#include <stdlib.h>
#include "atari_local.h"
#include "keyboard_module.h"
#include "usb_keycodes.h"

typedef struct { uint8_t code,button; } KEYBUTTON;

static const KEYBUTTON arrows[] = {
    { KEY_LEFT,PAD_LEFT },{ KEY_RIGHT,PAD_RIGHT },{ KEY_UP,PAD_UP },{ KEY_DOWN,PAD_DOWN },{ KEY_X,PAD_A },{ KEY_Z,PAD_B },{ KEY_SPACE,PAD_A },{ 0,0 }
};
static const KEYBUTTON letters[] = {
    { KEY_A,PAD_LEFT },{ KEY_D,PAD_RIGHT },{ KEY_W,PAD_UP },{ KEY_S,PAD_DOWN },{ KEY_H,PAD_A },{ KEY_G,PAD_B },{ 0,0 }
};
static const struct { const char *name;const KEYBUTTON *keys[2]; } layouts[PAD_LAYOUTS] = {
    { "Arrows left, WASD right",{ arrows,letters } },
    { "WASD left, arrows right",{ letters,arrows } },
    { "Not used",{ NULL,NULL } }
};
//
//      The keypads, from their top left : 1 2 3, 4 5 6, 7 8 9, * 0 #
//
static const uint8_t keypads[2][12] = {
    { KEY_1,KEY_2,KEY_3,KEY_4,KEY_5,KEY_6,KEY_7,KEY_8,KEY_9,KEY_MINUS,KEY_0,KEY_EQUAL },
    { KEY_KP7,KEY_KP8,KEY_KP9,KEY_KP4,KEY_KP5,KEY_KP6,KEY_KP1,KEY_KP2,KEY_KP3,KEY_KPDOT,KEY_KP0,KEY_KPENTER }
};
static const char *const portNames[PORTS + 1] = { "Nothing","Joystick","Paddles","Keypad","Driving controller","Light gun","Trackball","Automatic" };

#define TURN            (10000)                                                     // All of a paddle's travel
#define PADDLE_STEP     (180)                                                       // With a key held, in a frame
#define MOUSE_STEP      (12)                                                        // For each of the mouse's
#define POT_LEAST       (4 * TIA_LINE)                                              // Clocks, all the way to the right
#define POT_MOST        (330 * TIA_LINE)                                            // and to the left
#define DRIVE_FRAMES    (3)                                                         // Between its steps, with a key held
#define DRIVE_MOUSE     (24)
#define BALL_STEP       (8)                                                         // As if the mouse had moved so far, in a frame
#define BALL_MOST       (16)                                                        // Changes in a frame. More would be missed.
#define AIM_STEP        (3)

static int layout = 0;
static uint8_t pads[PAD_PLAYERS],held[PAD_PLAYERS],buttons[PAD_PLAYERS];            // From gamepads, from control.py, and all of them
static int8_t stickX[PAD_PLAYERS];
static uint16_t heldKeys[2],padKeys[2];                                             // Keypads
static int wantedPorts[2] = { PORTS,PORTS };
static int switches = 0;
static bool isSelect,isReset,wasGrey;
static int turn[PAD_PLAYERS] = { TURN / 2,TURN / 2,TURN / 2,TURN / 2 };             // Paddles
static int lastStick[PAD_PLAYERS];
static int drive[2],driveWait[2];                                                   // Driving controllers' counts
static int ballX,ballY,byX,byY;                                                     // The trackball's, at the start of this frame, and how far it goes in it
static bool isBallLeft,isBallUp;
static uint32_t updatedAt;
static int mouseMoved,mouseMovedY,mouseButtons;
static int aimX = -1,aimY = -1;
static bool isPulled;
static uint8_t directions = 0xFF;
static bool isRolling = false;

void PADReset(void) { mouseMoved = mouseMovedY = 0; }
void PADSetGamepad(int n,uint8_t b,int x,int y) { pads[n & 3] = b;stickX[n & 3] = x; }
void PADHold(int n,uint8_t b) { held[n & 3] = b; }
void PADHoldKeypad(int n,uint16_t keys) { heldKeys[n & 1] = keys; }
void PADTurn(int n,int percent) { if (percent >= 0) turn[n & 3] = (percent > 100 ? 100 : percent) * TURN / 100; }
void PADSetKeys(int n) { layout = n; }
int PADGetKeys(void) { return layout; }
const char *PADKeysName(int n) { return layouts[n].name; }
void PADSetPort(int port,int kind) { wantedPorts[port] = kind; }
int PADGetPort(int port) { return wantedPorts[port]; }
int KEEPINRAM(PADPort)(int port) { return (wantedPorts[port] != PORTS) ? wantedPorts[port] : cartridge.ports[port]; }
const char *PADPortName(int kind) { return portNames[kind]; }
void PADSetSwitches(int n) { switches = n; }
int PADGetSwitches(void) { return switches; }
void PADMouse(int dx,int dy,int b) { mouseMoved += dx;mouseMovedY += dy;mouseButtons = b; }
void PADAim(int x,int y,bool pulled) { aimX = x;aimY = y;isPulled = pulled; }
bool KEEPINRAM(PADIsGunUsed)(void) { return PADPort(0) == PORT_GUN || PADPort(1) == PORT_GUN; }
void KEEPINRAM(PADCross)(int16_t *x,int16_t *y) { *x = PADIsGunUsed() ? aimX : -1;*y = aimY; }

/**
 * @brief      A stick can't be pushed left and right, or up and down. A keyboard can.
 */
static uint8_t _Possible(uint8_t b) {
    if ((b & (PAD_LEFT | PAD_RIGHT)) == (PAD_LEFT | PAD_RIGHT)) b &= ~(PAD_LEFT | PAD_RIGHT);
    if ((b & (PAD_UP | PAD_DOWN)) == (PAD_UP | PAD_DOWN)) b &= ~(PAD_UP | PAD_DOWN);
    return b;
}

static void _TurnPaddle(int n) {
    int by = 0;
    if (buttons[n] & PAD_LEFT) by -= PADDLE_STEP;
    if (buttons[n] & PAD_RIGHT) by += PADDLE_STEP;
    if (n == 0) by += mouseMoved * MOUSE_STEP;
    turn[n] += by;
    if (stickX[n] != lastStick[n]) { lastStick[n] = stickX[n];turn[n] = (stickX[n] + 128) * TURN / 255; } // (A gamepad's stick is where it is.)
    turn[n] = (turn[n] < 0) ? 0 : (turn[n] > TURN) ? TURN : turn[n];
}

static void _TurnWheel(int port) {
    static int moved = 0;
    const int by = ((buttons[port] & PAD_RIGHT) ? 1 : 0) - ((buttons[port] & PAD_LEFT) ? 1 : 0);
    if (by == 0) driveWait[port] = 0;
    else if (--driveWait[port] <= 0) { driveWait[port] = DRIVE_FRAMES;drive[port] += by; }
    if (port == 0) { moved += mouseMoved;drive[0] += moved / DRIVE_MOUSE;moved %= DRIVE_MOUSE; }
}

/**
 * @brief      A port's four lines, as the low 4 bits : right, left, down, up
 */
static uint8_t KEEPINRAM(_Lines)(int port) {
    static const uint8_t gray[4] = { 3,1,0,2 };
    const uint8_t b = buttons[port];
    switch (PADPort(port)) {
        case PORT_JOYSTICK:     return 15 & ~(((b & PAD_RIGHT) ? 8 : 0) | ((b & PAD_LEFT) ? 4 : 0) | ((b & PAD_DOWN) ? 2 : 0) | ((b & PAD_UP) ? 1 : 0));
        case PORT_PADDLES: {
            const bool one = (buttons[port * 2] & PAD_A) || (port == 0 && (mouseButtons & 1)),two = (buttons[port * 2 + 1] & PAD_A) || (port == 0 && (mouseButtons & 2));
            return 15 & ~((one ? 8 : 0) | (two ? 4 : 0));
        }
        case PORT_DRIVING:      return 12 | gray[drive[port] & 3];
        case PORT_GUN:          return (isPulled || (b & PAD_A)) ? 14 : 15;
        case PORT_TRACKBALL: {                                                      // Games look at it many times in a frame, and count the changes.
            const uint32_t frame = MCHRate() / 60,since = c65.cycle - updatedAt,part = (since < frame) ? since * 16 / frame : 16;
            const int x = ballX + byX * (int)part / 16,y = ballY + byY * (int)part / 16;
            return (isBallLeft ? 0 : 1) | ((x & 1) << 1) | (isBallUp ? 0 : 4) | ((y & 1) << 3);
        }
    }
    return 15;
}

static void _RollBall(void) {
    int x = 0,y = 0;
    for (int port = 0;port < 2;port++) if (PADPort(port) == PORT_TRACKBALL) {
        const uint8_t b = buttons[port];
        x += ((b & PAD_RIGHT) ? BALL_STEP : 0) - ((b & PAD_LEFT) ? BALL_STEP : 0);y += ((b & PAD_DOWN) ? BALL_STEP : 0) - ((b & PAD_UP) ? BALL_STEP : 0);
    }
    x += mouseMoved;y += mouseMovedY;
    if (x != 0) isBallLeft = x < 0;
    if (y != 0) isBallUp = y < 0;
    ballX += byX;ballY += byY;
    byX = (abs(x) + 1) / 2;byY = (abs(y) + 1) / 2;
    if (byX > BALL_MOST) byX = BALL_MOST;
    if (byY > BALL_MOST) byY = BALL_MOST;
}

/**
 * @brief      The gun can be pointed with a stick too.
 */
static void _MoveAim(uint8_t b) {
    if (!(b & (PAD_LEFT | PAD_RIGHT | PAD_UP | PAD_DOWN))) return;
    if (aimX < 0) { aimX = MCH_WIDTH / 2;aimY = MCH_ROWS / 2; }
    aimX += ((b & PAD_RIGHT) ? AIM_STEP : 0) - ((b & PAD_LEFT) ? AIM_STEP : 0);aimY += ((b & PAD_DOWN) ? AIM_STEP : 0) - ((b & PAD_UP) ? AIM_STEP : 0);
    aimX = (aimX < 0) ? 0 : (aimX >= MCH_WIDTH) ? MCH_WIDTH - 1 : aimX;aimY = (aimY < 0) ? 0 : (aimY >= MCH_ROWS) ? MCH_ROWS - 1 : aimY;
}

void PADUpdate(void) {
    uint8_t all = 0;
    for (int n = 0;n < PAD_PLAYERS;n++) {
        uint8_t keys = 0;
        if (n < 2) for (const KEYBUTTON *k = layouts[layout].keys[n];k != NULL && k->code != 0;k++) if (KBDIsUSBKeyDown(k->code)) keys |= k->button;
        buttons[n] = _Possible(pads[n] | held[n] | keys);
        all |= buttons[n];
    }
    isSelect = (all & PAD_SELECT) || KBDIsUSBKeyDown(KEY_TAB);
    isReset = (all & PAD_RESET) || KBDIsUSBKeyDown(KEY_ENTER);
    for (int port = 0;port < 2;port++) {
        padKeys[port] = heldKeys[port];
        if (PADPort(port) == PORT_KEYPAD) for (int i = 0;i < 12;i++) if (KBDIsUSBKeyDown(keypads[port][i])) padKeys[port] |= 1 << i;
        if (PADPort(port) == PORT_PADDLES) { _TurnPaddle(port * 2);_TurnPaddle(port * 2 + 1); }
        if (PADPort(port) == PORT_DRIVING) _TurnWheel(port);
        if (PADPort(port) == PORT_GUN) _MoveAim(buttons[port]);
    }
    _RollBall();
    updatedAt = c65.cycle;
    isRolling = PADPort(0) == PORT_TRACKBALL || PADPort(1) == PORT_TRACKBALL;
    directions = (_Lines(0) << 4) | _Lines(1);
    mouseMoved = mouseMovedY = 0;
}

uint8_t KEEPINRAM(PADDirections)(void) { return isRolling ? (_Lines(0) << 4) | _Lines(1) : directions; }

uint8_t KEEPINRAM(PADSwitches)(void) {
    return 0x34 | (isReset ? 0 : 1) | (isSelect ? 0 : 2) | ((switches & SWITCH_GREY) ? 0 : 8) | ((switches & SWITCH_LEFT) ? 0x40 : 0) | ((switches & SWITCH_RIGHT) ? 0x80 : 0);
}

static bool KEEPINRAM(_Key)(int port,int column,uint8_t rows) {                     // rows : a port's four bits
    for (int row = 0;row < 4;row++) if (!(rows & (1 << row)) && (padKeys[port] & (1 << (row * 3 + column)))) return true;
    return false;
}

bool KEEPINRAM(PADFire)(int port,uint8_t rows) {
    switch (PADPort(port)) {
        case PORT_KEYPAD:       return _Key(port,2,(port == 0) ? rows >> 4 : rows & 15);
        case PORT_JOYSTICK:     return (buttons[port] & ((cartridge.system == SYSTEM_7800) ? PAD_A | PAD_B : PAD_A)) != 0;
        case PORT_DRIVING:      return (buttons[port] & PAD_A) != 0 || (port == 0 && (mouseButtons & 1));
        case PORT_TRACKBALL:    return (buttons[port] & PAD_A) != 0 || mouseButtons != 0;
    }
    return false;
}

bool KEEPINRAM(PADPot)(int n,uint32_t clocks,bool isDumped,uint8_t rows) {
    const int port = n >> 1;
    switch (PADPort(port)) {
        case PORT_PADDLES:      return !isDumped && clocks >= POT_LEAST + (uint32_t)(TURN - turn[n]) * ((POT_MOST - POT_LEAST) / TURN);
        case PORT_KEYPAD:       return !_Key(port,n & 1,(port == 0) ? rows >> 4 : rows & 15);
        case PORT_JOYSTICK:     return cartridge.system == SYSTEM_7800 && (buttons[port] & ((n & 1) ? PAD_A : PAD_B)) != 0;
    }
    return false;
}
