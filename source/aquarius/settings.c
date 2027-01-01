// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      settings.c
//      Purpose :   Keeps the menu's settings in a file on the storage.
//      Date :      23rd December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      The file is aquarius.cfg : a line for each, its name and a number. A
//      line that isn't known, or a number that can't be, is ignored. It is written when the menu
//      closes, if something was changed. The command line's options are used after it is read, and
//      aren't kept.
//

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "menu.h"
#include "aquarius_module.h"
#include "aqvideo_module.h"
#include "network_module.h"
#include "storage_module.h"

#ifdef RUNTIME
#define FILE_NAME       "/aquarius.cfg"
#else
#define FILE_NAME       "/software/aquarius-plus/aquarius.cfg"                      // The rest of the card is for other things.
#endif
#define OLD_NAME        "/aqplus.cfg"                                               // What it was, until 25th December 2026
#define FILE_SIZE       (512)                                                       // The most that is read

static int _GetSpeed(void) { return (AQGetRunSpeed() == 0) ? 2 : AQGetTurbo() ? 1 : 0; }
static void _SetSpeed(int n) { AQSetTurbo(n == 1);AQSetSpeed(n == 2 ? 0 : 1); }
static int _GetWide(void) { return AQVIsWide(); }
static void _SetWide(int n) { AQVSetWide(n != 0); }
static int _GetSkip(void) { return AQGetSkipStart(); }
static void _SetSkip(int n) { AQSetSkipStart(n != 0); }
static int _GetController(void) { return AQGetKeyboardController(); }
static void _SetController(int n) { AQSetKeyboardController(n != 0); }
static int _GetTape(void) { return AQGetTapeFast(); }
static void _SetTape(int n) { AQSetTapeFast(n != 0); }
static int _GetNetwork(void) { return NETIsOn(); }
static void _SetNetwork(int n) { NETSetOn(n != 0); }

static const struct {
    const char *name;
    int low,high;                                                                   // What it can be
    int (*get)(void);
    void (*set)(int value);
} settings[] = {
    { "speed",0,2,_GetSpeed,_SetSpeed },                                            // Normal, 7.16MHz, turbo
    { "wide",0,1,_GetWide,_SetWide },                                               // 704 x 480
    { "skip",0,1,_GetSkip,_SetSkip },                                               // Skip the first screen
    { "handkeys",0,1,_GetController,_SetController },                               // Keys are a hand controller
    { "mouse",1,AQ_MOUSE_SPEEDS,AQGetMouseDivisor,AQSetMouseDivisor },              // Its movement is divided by this
    { "tapefast",0,1,_GetTape,_SetTape },                                          // Flat out while a tape is read
    { "network",0,1,_GetNetwork,_SetNetwork },                                     // On
    { "zone",0,NET_ZONES - 1,NETGetZone,NETSetZone }                               // Its number, in clock.c
};

#define SETTINGS        ((int)(sizeof(settings) / sizeof(settings[0])))

/**
 * @brief      Read the settings, if there are any. The storage must have been started.
 */
void SETLoad(void) {
    char data[FILE_SIZE+1],name[16];
    int value;
    int32_t h = STGIsAvailable() ? FSOpenMode(FILE_NAME,FSMODE_READ) : -1;
    if (h < 0 && STGIsAvailable()) h = FSOpenMode(OLD_NAME,FSMODE_READ);
    if (h < 0) return;
    int32_t size = FSRead(h,data,FILE_SIZE);
    FSClose(h);
    data[size < 0 ? 0 : size] = '\0';
    for (char *line = strtok(data,"\r\n");line != NULL;line = strtok(NULL,"\r\n")) {
        if (sscanf(line,"%15s %d",name,&value) != 2) continue;
        for (int i = 0;i < SETTINGS;i++) {
            if (strcmp(name,settings[i].name) == 0 && value >= settings[i].low && value <= settings[i].high) settings[i].set(value);
        }
    }
}

/**
 * @brief      Write the settings.
 *
 * @return     false if they can't be.
 */
bool SETSave(void) {
    char data[FILE_SIZE];
    int size = 0;
    for (int i = 0;i < SETTINGS;i++) size += snprintf(data + size,sizeof(data) - size,"%s %d\n",settings[i].name,settings[i].get());
    #ifndef RUNTIME
    if (STGIsAvailable()) FSCreateDirectory("/software"),FSCreateDirectory("/software/aquarius-plus");
    #endif
    int32_t h = STGIsAvailable() ? FSOpenMode(FILE_NAME,FSMODE_WRITE | FSMODE_CREATE) : -1;
    if (h < 0) return false;
    bool ok = FSWrite(h,data,size) == size;
    return FSClose(h) >= 0 && ok;
}
