// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      settings.c
//      Purpose :   The settings, and keeping them in a file on the storage.
//      Date :      26th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Each console has its own, in its own directory : atari7800.cfg and atari2600.cfg. There is a line for each, its name
//      and value. A line that isn't known, or a value that can't be, is ignored. They are written when the menu closes, if
//      something was changed. Only the file of the console last used names a cartridge, which is how it is known. The command
//      line's options are used after they are read. (From the BBC emulator's settings.c.)
//

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "menu.h"
#include "input.h"
#include "atari_module.h"
#include "sound_module.h"
#include "display_module.h"
#include "storage_module.h"

#define CONSOLES        (2)
static const struct { char *directory,*file; } places[CONSOLES] = {
    #ifdef RUNTIME
    { "/","/atari7800.cfg" },{ "/","/atari2600.cfg" }
    #else
    { "/software/atari-7800","/software/atari-7800/atari7800.cfg" },{ "/software/atari-7800","/software/atari-7800/atari2600.cfg" } // The rest of the card is for other things.
    #endif
};
#define FILE_SIZE       (2048)                                                      // The most that is read
#define USUAL_VOLUME    (70)

static int volume = USUAL_VOLUME;

int SETGetVolume(void) { return volume; }
void SETSetVolume(int percent) { volume = percent;SNDSetVolume(percent); }

static int _Left(void) { return PADGetPort(0); }
static int _Right(void) { return PADGetPort(1); }
static void _SetLeft(int kind) { PADSetPort(0,kind); }
static void _SetRight(int kind) { PADSetPort(1,kind); }

static const struct {
    const char *name;
    int low,high;                                                                   // What it can be
    int (*get)(void);
    void (*set)(int value);
} settings[] = {
    { "region",0,REGIONS,MCHGetRegion,MCHSetRegion },
    { "shape",0,VID_SHAPES - 1,VIDGetShape,VIDSetShape },
    { "left",0,PORTS,_Left,_SetLeft },
    { "right",0,PORTS,_Right,_SetRight },
    { "switches",0,7,PADGetSwitches,PADSetSwitches },
    { "rom",0,1,MCHGetStart,MCHSetStart },
    { "keys",0,PAD_LAYOUTS - 1,PADGetKeys,PADSetKeys },
    { "volume",0,100,SETGetVolume,SETSetVolume }
};

#define SETTINGS        ((int)(sizeof(settings) / sizeof(settings[0])))

static int console = 0;                                                             // Whose are in use
static struct {
    int values[SETTINGS];
    char cartridge[FS_MAXFILENAMESIZE+1];                                           // As its file says
    bool isChanged;                                                                 // Its file needs writing.
} kept[CONSOLES];

static int _Console(void) { return (cartridge.system == SYSTEM_2600) ? 1 : 0; }

static void _Keep(void) {
    for (int i = 0;i < SETTINGS;i++) {
        const int value = settings[i].get();
        if (kept[console].values[i] != value) kept[console].isChanged = true;
        kept[console].values[i] = value;
    }
}

static void _Read(int n) {
    char data[FILE_SIZE+1];
    int32_t h = STGIsAvailable() ? FSOpenMode(places[n].file,FSMODE_READ) : -1;
    if (h < 0) return;
    int32_t size = FSRead(h,data,FILE_SIZE);
    FSClose(h);
    data[size < 0 ? 0 : size] = '\0';
    for (char *line = strtok(data,"\r\n");line != NULL;line = strtok(NULL,"\r\n")) {
        char *value = strchr(line,' ');
        if (value == NULL) continue;
        *value++ = '\0';
        const int number = atoi(value);
        if (strcmp(line,"cartridge") == 0) snprintf(kept[n].cartridge,sizeof(kept[n].cartridge),"%s",value);
        for (int i = 0;i < SETTINGS;i++)
            if (strcmp(line,settings[i].name) == 0 && number >= settings[i].low && number <= settings[i].high) kept[n].values[i] = number;
    }
}

static bool _Write(int n) {
    char data[FILE_SIZE];
    int size = 0;
    for (int i = 0;i < SETTINGS;i++) size += snprintf(data + size,sizeof(data) - size,"%s %d\n",settings[i].name,kept[n].values[i]);
    if (kept[n].cartridge[0] != '\0') size += snprintf(data + size,sizeof(data) - size,"cartridge %s\n",kept[n].cartridge);
    if (size >= (int)sizeof(data)) return false;
    if (STGIsAvailable()) FSCreateDirectory(places[n].directory);                   // A new card hasn't got it.
    int32_t h = STGIsAvailable() ? FSOpenMode(places[n].file,FSMODE_WRITE | FSMODE_CREATE) : -1;
    if (h < 0) return false;
    const bool ok = FSWrite(h,data,size) == size;
    kept[n].isChanged = false;
    return FSClose(h) >= 0 && ok;
}

/**
 * @brief      Read the settings, if there are any, and put in the last cartridge. The storage must have been started.
 */
void SETLoad(void) {
    for (int n = 0;n < CONSOLES;n++) {
        for (int i = 0;i < SETTINGS;i++) kept[n].values[i] = settings[i].get();
        _Read(n);
    }
    console = (kept[0].cartridge[0] == '\0' && kept[1].cartridge[0] != '\0') ? 1 : 0;
    const char *name = kept[console].cartridge;
    if (name[0] != '\0' && !CARInsert(name)) LOG("%s : %s",name,CARProblem());
    for (int i = 0;i < SETTINGS;i++) settings[i].set(kept[console].values[i]);
}

/**
 * @brief      A cartridge has been put in. If it is for the other console, change to that one's settings, but for the volume.
 */
void SETChangeConsole(void) {
    if (!cartridge.isIn || _Console() == console) return;
    _Keep();
    console = _Console();
    for (int i = 0;i < SETTINGS;i++) if (settings[i].get != SETGetVolume) settings[i].set(kept[console].values[i]);
}

/**
 * @brief      Write the settings.
 *
 * @return     false if they can't be.
 */
bool SETSave(void) {
    if (cartridge.isIn) console = _Console();                                       // (-load and -start don't change over.)
    _Keep();
    const char *where = CARWhere();
    snprintf(kept[console].cartridge,sizeof(kept[console].cartridge),"%s",(where[0] == '/') ? where : "");
    const int other = 1 - console;
    if (kept[other].cartridge[0] != '\0') { kept[other].cartridge[0] = '\0';kept[other].isChanged = true; }
    const bool ok = _Write(console);
    return (!kept[other].isChanged || _Write(other)) && ok;
}
