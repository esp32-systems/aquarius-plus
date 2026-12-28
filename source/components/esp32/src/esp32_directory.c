// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      esp32_directory.c
//      Purpose :   The Aquarius+'s ESP32 : reading directories.
//      Date :      23rd December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      A directory is read whole when it is opened, and sorted : directories first, then by
//      name. READDIR gives an entry at a time from that, so it doesn't change if files do.
//

#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <ctype.h>
#include "esp32_module_local.h"

#define MAX_DIRECTORIES     (10)

typedef struct {
    uint32_t size;
    uint16_t date,time;
    bool isDirectory;
    char *name;
} ENTRY;

static struct {
    bool open;
    ENTRY *entries;
    int count,room;                                                                 // How many there are, and room for
    int next;                                                                       // The next one to read
} directories[MAX_DIRECTORIES];

/**
 * @brief      Does a name match one with ? (any character) and * (any number) in it ? In any
 *             case.
 */
static bool _Matches(const char *name,const char *wild) {
    const char *star = NULL,*from = NULL;                                           // The last *, and what it matched up to
    while (*name != '\0') {
        if (*wild == '*') { star = ++wild;from = name; }
        else if (*wild == '?' || tolower((unsigned char)*wild) == tolower((unsigned char)*name)) { wild++;name++; }
        else if (star != NULL) { wild = star;name = ++from; }                       // It matches one more.
        else return false;
    }
    while (*wild == '*') wild++;
    return *wild == '\0';
}

static int _Compare(const void *a,const void *b) {
    const ENTRY *e1 = a,*e2 = b;
    if (e1->isDirectory != e2->isDirectory) return e1->isDirectory ? -1 : 1;
    return strcasecmp(e1->name,e2->name);
}

/**
 * @brief      Add an entry.
 *
 * @return     false if there is no memory.
 */
static bool _Add(int n,const FSOBJECTINFO *info,const char *name) {
    if (directories[n].count == directories[n].room) {
        int room = directories[n].room + 64;
        ENTRY *more = realloc(directories[n].entries,room * sizeof(ENTRY));
        if (more == NULL) return false;
        directories[n].entries = more;directories[n].room = room;
    }
    ENTRY *entry = &directories[n].entries[directories[n].count];
    *entry = (ENTRY){ .size = info->size,.date = info->date,.time = info->time,.isDirectory = info->isDirectory,
                      .name = strdup(name) };
    if (entry->name == NULL) return false;
    directories[n].count++;
    return true;
}

/**
 * @brief      Add what is in a directory of the storage.
 *
 * @return     0, or an error
 */
static int _AddStorage(int n,char *path,int flags,const char *wild) {
    FSOBJECTINFO info;
    char full[ESP_FULL_SIZE + FS_MAXFILENAMESIZE + 2],shortName[FS_SHORTNAMESIZE + 1];
    int32_t handle = FSOpenDirectory(path),error;
    if (handle < 0) return ESPMapError(handle);
    while ((error = FSReadDirectory(handle,&info)) == 0 || error == FSERR_BADNAME) {
        if (error != 0 || strcmp(info.name,".") == 0 || strcmp(info.name,"..") == 0) continue;
        if (!(flags & DIR_HIDDEN) && (info.isHidden || info.name[0] == '.')) continue;
        char *name = info.name;
        if (flags & DIR_SHORT) {
            snprintf(full,sizeof(full),"%s/%s",path[1] != '\0' ? path : "",info.name);
            if (FSGetShortName(full,shortName) == 0) name = shortName;
        }
        if (wild != NULL && !(info.isDirectory && (flags & DIR_ALWAYS)) && !_Matches(name,wild)) continue;
        if (!_Add(n,&info,name)) { error = FSERR_SYSTEM;break; }
    }
    FSCloseDirectory(handle);
    return (error == FSERR_EOF) ? 0 : ESPMapError(error);
}

/**
 * @brief      Add esp: 's files. It has no directories.
 *
 * @return     0, or an error
 */
static int _AddBuiltIn(int n,const char *path,int flags,const char *wild) {
    if (flags & DIR_SHORT) return ESPERR_PARAMETER;                                 // (As the real one does)
    if (path[1] != '\0') return ESPERR_NOTFOUND;
    for (const AQROM *rom = espFiles;rom->name != NULL;rom++) {
        FSOBJECTINFO info = { .size = rom->size,.date = rom->date,.time = rom->time };
        if (!ESPHASFILE(rom) || (wild != NULL && !_Matches(rom->name,wild))) continue;
        if (!_Add(n,&info,rom->name)) return ESPERR_OTHER;
    }
    return 0;
}

/**
 * @brief      OPENDIR, OPENDIR83 and OPENDIREXT.
 *
 * @param[in]  name   The directory. The last part can have wildcards, for what is in it.
 * @param[in]  flags  DIR_ values
 * @param[in]  skip   How many entries to skip
 *
 * @return     Directory number, or an error
 */
int ESPOpenDirectory(const char *name,int flags,int skip) {
    ESPPLACE place;
    char path[ESP_PATH_SIZE],wildcard[ESP_PATH_SIZE],*wild = NULL;
    int n = 0;
    while (n < MAX_DIRECTORIES && directories[n].open) n++;
    if (n == MAX_DIRECTORIES) return ESPERR_TOOMANY;
    if (!ESPResolve(name,&place,path)) return ESPERR_NOTFOUND;
    if (place == PLACE_NETWORK) return ESPERR_OTHER;

    char *last = strrchr(path,'/');
    if (strpbrk(last,"?*") != NULL) {
        strcpy(wildcard,last + 1);wild = wildcard;
        last[last == path ? 1 : 0] = '\0';                                          // (The top is still /.)
    }
    directories[n].open = true;
    char real[ESP_FULL_SIZE];
    int error = (place == PLACE_STORAGE) ? _AddStorage(n,ESPOnStorage(path,real),flags,wild) : _AddBuiltIn(n,path,flags,wild);
    if (error == 0 && (flags & DIR_PARENT) && path[1] != '\0' && (wild == NULL || (flags & DIR_ALWAYS) || _Matches("..",wild))) {
        FSOBJECTINFO up = { .isDirectory = true };
        if (!_Add(n,&up,"..")) error = ESPERR_OTHER;
    }
    if (error != 0) { ESPCloseDirectory(n);return error; }
    if (directories[n].count > 0) qsort(directories[n].entries,directories[n].count,sizeof(ENTRY),_Compare);
    directories[n].next = skip;
    return n;
}

/**
 * @brief      READDIR
 *
 * @param[in]  n     Directory number
 * @param      info  Filled in, but not its name
 * @param      name  Set to its name
 *
 * @return     0, or an error
 */
int ESPReadDirectory(int n,FSOBJECTINFO *info,const char **name) {
    if (n >= MAX_DIRECTORIES || !directories[n].open) return ESPERR_PARAMETER;
    if (directories[n].next >= directories[n].count) return ESPERR_EOF;
    const ENTRY *entry = &directories[n].entries[directories[n].next++];
    info->isDirectory = entry->isDirectory;info->size = entry->size;
    info->date = entry->date;info->time = entry->time;
    *name = entry->name;
    return 0;
}

int ESPCloseDirectory(int n) {
    if (n >= MAX_DIRECTORIES || !directories[n].open) return ESPERR_PARAMETER;
    for (int i = 0;i < directories[n].count;i++) free(directories[n].entries[i].name);
    free(directories[n].entries);
    memset(&directories[n],0,sizeof(directories[n]));
    return 0;
}

void ESPCloseDirectories(void) {
    for (int i = 0;i < MAX_DIRECTORIES;i++) if (directories[i].open) ESPCloseDirectory(i);
}
