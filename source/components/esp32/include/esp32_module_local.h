// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      esp32_module_local.h
//      Purpose :   The ESP32 : internals.
//      Date :      23rd December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once

#include "esp32_module.h"
#include "storage_module.h"

#define ESPERR_NOTFOUND     (-1)                                                    // The first byte of a reply that failed
#define ESPERR_TOOMANY      (-2)
#define ESPERR_PARAMETER    (-3)
#define ESPERR_EOF          (-4)
#define ESPERR_EXISTS       (-5)
#define ESPERR_OTHER        (-6)
#define ESPERR_NODISK       (-7)
#define ESPERR_NOTEMPTY     (-8)
#define ESPERR_PROTECTED    (-9)

void ESPReply(uint8_t data);                                                        // Add to the reply.
void ESPReplyWord(uint32_t data);                                                   // 16 bits, low byte first
void ESPReplyLong(uint32_t data);                                                   // 32 bits
void ESPReplyText(const char *text);                                                // With its 0

//
//      Files (esp32_files.c). Those that return an int give an error if it is below 0.
//
#define ESP_PATH_SIZE       (512)

typedef enum { PLACE_STORAGE,PLACE_BUILTIN,PLACE_NETWORK } ESPPLACE;                // The SD card, esp: , or http: and tcp:

#define OPEN_APPEND         (0x04)
#define OPEN_CREATE         (0x08)
#define OPEN_TRUNCATE       (0x10)
#define OPEN_NEW            (0x20)

extern const AQROM *espFiles;                                                       // The esp: files, and fpgarom.bin, which isn't
#define ESPHASFILE(rom)     (strcmp((rom)->name,"fpgarom.bin") != 0)                 // one of them

int ESPMapError(int32_t error);
bool ESPResolve(const char *name,ESPPLACE *place,char *path);

#define ESP_FULL_SIZE       (ESP_PATH_SIZE + 16)
char *ESPOnStorage(const char *path,char *full);
//
//      Opening, reading and writing on the network return ESP_LATER. Then ESPLateResult() gives the
//      result, once it is known.
//
#define ESP_LATER           (-1000)
bool ESPIsLate(void);
bool ESPLateResult(bool wait,int *result,uint8_t *data);

int ESPOpen(int flags,const char *name);
int ESPClose(int n);
int ESPRead(int n,uint8_t *data,int size);
int ESPWrite(int n,const uint8_t *data,int size);
int32_t ESPSeek(int n,int32_t offset,int from);
int32_t ESPTell(int n);
int ESPReadLine(int n,char *text,int size);
void ESPCloseAll(void);
void ESPFilesReset(void);
int ESPDelete(const char *name);
int ESPRename(const char *oldName,const char *newName);
int ESPMakeDirectory(const char *name);
int ESPStatus(const char *name,FSOBJECTINFO *info);
int ESPChangeDirectory(const char *name);
void ESPGetDirectory(char *text);

//
//      Directories (esp32_directory.c)
//
#define DIR_ALWAYS          (0x01)                                                  // Directories, whatever the wildcard
#define DIR_HIDDEN          (0x02)                                                  // Hidden ones, and those starting with .
#define DIR_PARENT          (0x04)                                                  // .. too, except at the top
#define DIR_SHORT           (0x08)                                                  // 8.3 names

int ESPOpenDirectory(const char *name,int flags,int skip);
int ESPReadDirectory(int n,FSOBJECTINFO *info,const char **name);
int ESPCloseDirectory(int n);
void ESPCloseDirectories(void);
