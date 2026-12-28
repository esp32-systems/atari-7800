// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      vcs_known.c
//      Purpose :   Finding out what is in a 2600 cartridge's file
//      Date :      28th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      A file for the 2600 is only its program : nothing says what board it was in, what was plugged in, or whose televisions it was for. The board is
//      guessed from its size, and then from instructions that use the hot addresses of one kind. The controllers are from its name,
//      and if that isn't known, from the instructions that read them.
//

#include <strings.h>
#include "atari_local.h"

const char *vcsWhy = "";

/**
 * @brief      How many times a piece of program is in it. The pattern is in hexadecimal, and .. is any byte
 */
static int _Count(const uint8_t *data,int size,const char *pattern) {
    int bytes[8],n = 0,count = 0;
    for (const char *p = pattern;*p != '\0' && n < 8;p += 2) {
        unsigned v = 0;
        bytes[n++] = (p[0] == '.') ? -1 : (sscanf(p,"%2x",&v) == 1) ? (int)v : -1;
    }
    for (int i = 0;i + n <= size;i++) {
        int j = 0;
        while (j < n && (bytes[j] < 0 || data[i + j] == bytes[j])) j++;
        if (j == n) count++;
    }
    return count;
}

static bool _HasAny(const uint8_t *data,int size,const char *const patterns[]) {
    for (int i = 0;patterns[i] != NULL;i++) if (_Count(data,size,patterns[i]) > 0) return true;
    return false;
}

/**
 * @brief      Boards with RAM have nothing in the file where it is : the same byte, or the same twice, at the start of every bank.
 */
static bool _HasRAM(const uint8_t *data,int size) {
    for (int bank = 0;bank < size;bank += 0x1000) if (memcmp(data + bank,data + bank + 128,128) != 0) return false;
    return true;
}

static const char *const looksE0[] = { "8DE01F","8DE05F","8DE9FF","0CE01F","ADE01F","ADE9FF","ADEDFF","ADF3BF",NULL };
static const char *const looksE7[] = { "ADE2FF","ADE5FF","ADE51F","ADE71F","0CE71F","8DE7FF","8DE71F",NULL };
static const char *const looksFE[] = { "2000D0C6C5","20C3F8A582","D0FB2073FE","2000F084D6",NULL };
static const char *const looksUA[] = { "8D4002","AD4002","BD1F02","2CC002","8DC002","ADC002",NULL };
static const char *const looksF8[] = { "ADF8FF","ADF9FF","ADF81F","ADF91F","2CF8FF","2CF9FF",NULL };
static const char *const looks0840[] = { "AD0008","AD4008","0C00084C","0C0FF8..",NULL };
static const char *const looksEF[] = { "0CE0FF","ADE0FF","0CE01F","ADE01F",NULL };
static const char *const looksX07[] = { "AD0D08","AD1D08","AD2D08","0C0D08","0C1D08","0C2D08",NULL };
static const char *const looksSB[] = { "BD0008","AD0008",NULL };
static const char *const looksCV[] = { "9DFFF3","9900F4",NULL };

static const char *_Guess(const uint8_t *data,int size) {
    const bool hasRAM = size >= 0x2000 && size % 0x1000 == 0 && _HasRAM(data,size);
    if (_Count(data,size,"4450432B") >= 2) { vcsWhy = "It has an ARM processor in it (DPC+), which isn't done";return NULL; }
    if (size >= 0x8000 && (_Count(data,size,"434446") >= 3 || _Count(data,size,"504C5553434446") > 0)) { vcsWhy = "It has an ARM processor in it (CDF), which isn't done";return NULL; }
    if (size >= 0x8000 && _Count(data,size,"42555300") >= 2) { vcsWhy = "It has an ARM processor in it (BUS), which isn't done";return NULL; }
    if (size >= 8448 && size % 8448 == 0) return "AR";
    if (size == 0x1800) return "AR";
    if (size <= 0x800) return _HasAny(data,size,looksCV) ? "CV" : "4K";
    if (size <= 0x1000) return _HasAny(data,size,looksCV) ? "CV" : "4K";
    if (size <= 0x2000) {
        if (hasRAM) return "F8SC";
        if (memcmp(data,data + 0x1000,size - 0x1000) == 0) return "4K";
        if (_HasAny(data,size,looksE0)) return "E0";
        if (_Count(data,size,"853EA900") > 0) return "3E";
        if (_Count(data,size,"853F") >= 2) return "3F";
        if (_HasAny(data,size,looksUA) && !_HasAny(data,size,looksF8)) return "UA";
        if (_HasAny(data,size,looksFE)) return "FE";
        if (_Count(data,size,"AD0008") > 0 && _Count(data,size,"AD4008") > 0) return "0840";
        return "F8";
    }
    if (size >= 0x2800 && size <= 0x2900) return "DPC";
    if (size == 0x3000) return _HasAny(data,size,looksE7) ? "E7" : "FA";
    if (size <= 0x4000) {
        if (hasRAM) return "F6SC";
        if (_HasAny(data,size,looksE7)) return "E7";
        if (_Count(data,size,"853EA900") > 0) return "3E";
        if (_Count(data,size,"853F") >= 2) return "3F";
        return "F6";
    }
    if (size == 0x5000 || size == 0x6000 || size == 0x7000) return "FA2";
    if (_Count(data,size,"853EA900") > 0 && _Count(data,size,"853F") >= 2) return "3E";
    if (size <= 0x8000) {
        if (hasRAM) return "F4SC";
        if (_Count(data,size,"853F") >= 3) return "3F";
        return "F4";
    }
    if (size <= 0x10000) {
        if (_Count(data,size,"853F") >= 3) return "3F";
        if (_Count(data,size,"45465343") > 0) return "EFSC";
        if (_HasAny(data,size,looksEF)) return hasRAM ? "EFSC" : "EF";
        if (_HasAny(data,size,looksX07)) return "X07";
        return "F0";
    }
    if (size <= 0x20000) {
        if (_Count(data,size,"44464446") > 0) return "DF";
        if (_Count(data,size,"44465343") > 0) return "DFSC";
        if (_Count(data,size,"853F") >= 3) return "3F";
        if (_HasAny(data,size,looksSB)) return "SB";
    } else if (size <= 0x40000) {
        if (_Count(data,size,"42464246") > 0) return "BF";
        if (_Count(data,size,"42465343") > 0) return "BFSC";
        if (_HasAny(data,size,looksSB)) return "SB";
    }
    if (_Count(data,size,"853F") >= 3) return "3F";
    vcsWhy = "Its board isn't one that this has";
    return NULL;
}

int VCSGuessBoard(const uint8_t *data,int size) {
    const char *name = _Guess(data,size);
    return (name == NULL) ? -1 : VCSFindBoard(name);
}

// *******************************************************************************************
//
//                                        What was plugged in
//
// *******************************************************************************************

static const struct { const char *name;uint8_t left,right; } known[] = {
    { "trackball",PORT_TRACKBALL,PORT_JOYSTICK },{ "trakball",PORT_TRACKBALL,PORT_JOYSTICK },{ "trak-ball",PORT_TRACKBALL,PORT_JOYSTICK },{ "cx-22",PORT_TRACKBALL,PORT_JOYSTICK },
    { "breakout",PORT_PADDLES,PORT_PADDLES },{ "warlords",PORT_PADDLES,PORT_PADDLES },{ "kaboom",PORT_PADDLES,PORT_PADDLES },
    { "circus atari",PORT_PADDLES,PORT_PADDLES },{ "night driver",PORT_PADDLES,PORT_PADDLES },{ "video olympics",PORT_PADDLES,PORT_PADDLES },
    { "pong sports",PORT_PADDLES,PORT_PADDLES },{ "street racer",PORT_PADDLES,PORT_PADDLES },{ "speedway ii",PORT_PADDLES,PORT_PADDLES },
    { "canyon bomber",PORT_PADDLES,PORT_PADDLES },{ "casino",PORT_PADDLES,PORT_PADDLES },{ "poker plus",PORT_PADDLES,PORT_PADDLES },
    { "demons to diamonds",PORT_PADDLES,PORT_PADDLES },{ "steeplechase",PORT_PADDLES,PORT_PADDLES },{ "eggomania",PORT_PADDLES,PORT_PADDLES },
    { "piece o' cake",PORT_PADDLES,PORT_PADDLES },{ "piece o cake",PORT_PADDLES,PORT_PADDLES },{ "picnic",PORT_PADDLES,PORT_PADDLES },
    { "bugs",PORT_PADDLES,PORT_PADDLES },{ "astroblast",PORT_PADDLES,PORT_PADDLES },{ "party mix",PORT_PADDLES,PORT_PADDLES },
    { "music machine",PORT_PADDLES,PORT_PADDLES },{ "guardian",PORT_PADDLES,PORT_PADDLES },{ "tac-scan",PORT_PADDLES,PORT_PADDLES },
    { "tac scan",PORT_PADDLES,PORT_PADDLES },{ "solar storm",PORT_PADDLES,PORT_PADDLES },{ "medieval mayhem",PORT_PADDLES,PORT_PADDLES },
    { "backgammon",PORT_PADDLES,PORT_PADDLES },{ "blackjack",PORT_PADDLES,PORT_PADDLES },{ "encounter at l-5",PORT_PADDLES,PORT_PADDLES },
    { "indy 500",PORT_DRIVING,PORT_DRIVING },{ "stell-a-sketch",PORT_DRIVING,PORT_DRIVING },{ "sprint master dc",PORT_DRIVING,PORT_DRIVING },
    { "basic programming",PORT_KEYPAD,PORT_KEYPAD },{ "brain games",PORT_KEYPAD,PORT_KEYPAD },{ "codebreaker",PORT_KEYPAD,PORT_KEYPAD },
    { "code breaker",PORT_KEYPAD,PORT_KEYPAD },{ "hunt & score",PORT_KEYPAD,PORT_KEYPAD },{ "hunt and score",PORT_KEYPAD,PORT_KEYPAD },
    { "a game of concentration",PORT_KEYPAD,PORT_KEYPAD },{ "concentration",PORT_KEYPAD,PORT_KEYPAD },{ "mathgranprix",PORT_JOYSTICK,PORT_JOYSTICK },
    { "alpha beam",PORT_KEYPAD,PORT_KEYPAD },{ "big bird",PORT_KEYPAD,PORT_KEYPAD },{ "cookie monster",PORT_KEYPAD,PORT_KEYPAD },
    { "grover's music",PORT_KEYPAD,PORT_KEYPAD },{ "oscar's trash",PORT_KEYPAD,PORT_KEYPAD },{ "magicard",PORT_KEYPAD,PORT_KEYPAD },
    { "star raiders",PORT_JOYSTICK,PORT_KEYPAD },{ "minigolf",PORT_JOYSTICK,PORT_JOYSTICK },{ "miniature golf",PORT_JOYSTICK,PORT_JOYSTICK },{ "sentinel",PORT_GUN,PORT_JOYSTICK },
    { "shooting arcade",PORT_GUN,PORT_JOYSTICK },{ "bobby is going home",PORT_JOYSTICK,PORT_JOYSTICK }
};

void VCSGuessPorts(const char *name,const uint8_t *data,int size,int ports[2]) {
    ports[0] = ports[1] = PORT_JOYSTICK;
    const char *slash = strrchr(name,'/');
    if (slash != NULL) name = slash + 1;
    for (int i = 0;i < (int)(sizeof(known) / sizeof(known[0]));i++) for (const char *p = name;*p != '\0';p++)
        if (strncasecmp(p,known[i].name,strlen(known[i].name)) == 0) { ports[0] = known[i].left;ports[1] = known[i].right;return; }
    static const char *const pots[] = { "B508","B538","A53810","243810","A50810","240810",NULL }; // lda INPT0,x ; lda INPT0 : bpl
    static const char *const buttons[] = { "A50C","A53C","240C","243C","A60C","A63C","B50C","B53C","A40C","050C","250C",NULL }; // Anything with INPT4
    if (_HasAny(data,size,pots) && !_HasAny(data,size,buttons)) ports[0] = ports[1] = PORT_PADDLES;
}
