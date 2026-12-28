// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      esp32_files.c
//      Purpose :   The Aquarius+'s ESP32 : its files.
//      Date :      23rd December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Names are in the current directory, unless they start with / or \, or with esp: , which
//      is the files built in. The storage component has its own current directory : it is only
//      given whole names here.
//

#include <stdio.h>
#include <string.h>
#include <strings.h>
#include "esp32_module_local.h"
#include "storage_module.h"
#include "network_module.h"

#define MAX_FILES       (10)

static char currentPath[ESP_PATH_SIZE] = "/";                                       // As ESPResolve() makes them
static ESPPLACE currentPlace = PLACE_STORAGE;

/**
 * @brief      Where one of the Aquarius's files is on the storage. The board's SD card has other computers' files on
 *             it too, so the Aquarius sees only its own directory, as if that were all of its card.
 *
 * @param[in]  path  From ESPResolve(), in PLACE_STORAGE
 * @param      full  ESP_FULL_SIZE characters
 *
 * @return     full
 */
char *ESPOnStorage(const char *path,char *full) {
    snprintf(full,ESP_FULL_SIZE,"%s%s",ESP_HOME,(ESP_HOME[0] != '\0' && strcmp(path,"/") == 0) ? "" : path);
    return full;
}

static struct {                                                                     // The open files
    bool open;
    int32_t handle;                                                                 // The storage's
    bool reads,writes;
    bool isNetwork;                                                                 // Then handle is the network's.
    const AQROM *builtIn;                                                           // For esp: , the file and where it is
    int32_t position;                                                               // up to
} files[MAX_FILES];

const AQROM *espFiles = NULL;
static NETREQUEST *late = NULL;                                                     // The network hasn't answered this,
static int lateFile;                                                                // which is for this file.

/**
 * @brief      The ESP32's error for one of the storage's, or 0 if there isn't one.
 */
int ESPMapError(int32_t error) {
    switch (error) {
        case 0:                                 return 0;
        case FSERR_BADNAME: case FSERR_EXIST:   return ESPERR_NOTFOUND;
        case FSERR_FOUND:                       return ESPERR_EXISTS;
        case FSERR_TOOMANY:                     return ESPERR_TOOMANY;
        case FSERR_PROTECTED:                   return ESPERR_PROTECTED;
        case FSERR_STORAGE:                     return ESPERR_NODISK;
        case FSERR_BADHANDLE: case FSERR_TYPE:  return ESPERR_PARAMETER;
        case FSERR_EOF:                         return ESPERR_EOF;
    }
    return ESPERR_OTHER;                                                            // (FSERR_DENIED is, on the real one.)
}

// *******************************************************************************************
//
//                                           Names
//
// *******************************************************************************************

/**
 * @brief      Add the parts of a name to a path, doing . and ..
 *
 * @return     false if it is too long.
 */
static bool _AddParts(char *path,const char *name) {
    while (*name != '\0') {
        size_t size = strcspn(name,"/\\");
        if (size == 2 && name[0] == '.' && name[1] == '.') {                        // Up one, but not from the top
            *strrchr(path,'/') = '\0';
            if (path[0] == '\0') strcpy(path,"/");
        } else if (size > 0 && !(size == 1 && name[0] == '.')) {
            size_t length = strlen(path);
            if (length + size + 2 > ESP_PATH_SIZE) return false;
            if (length > 1) path[length++] = '/';
            memcpy(path + length,name,size);path[length + size] = '\0';
        }
        name += size;
        if (*name != '\0') name++;
    }
    return true;
}

/**
 * @brief      Find what a name means.
 *
 * @param[in]  name   The name
 * @param      place  Set to where it is
 * @param      path   ESP_PATH_SIZE characters : / then the parts, with / between them. On the
 *                    network, all of it.
 *
 * @return     false if it is too long.
 */
bool ESPResolve(const char *name,ESPPLACE *place,char *path) {
    if (strncasecmp(name,"http://",7) == 0 || strncasecmp(name,"https://",8) == 0 || strncasecmp(name,"tcp://",6) == 0) {
        *place = PLACE_NETWORK;
        if (strlen(name) >= ESP_PATH_SIZE) return false;
        strcpy(path,name);
        return true;
    }
    *place = PLACE_STORAGE;strcpy(path,"/");
    if (strncasecmp(name,"esp:",4) == 0) { *place = PLACE_BUILTIN;name += 4; }
    else if (name[0] != '/' && name[0] != '\\') { *place = currentPlace;strcpy(path,currentPath); }
    return _AddParts(path,name);
}

/**
 * @brief      Find one of esp: 's files, in any case.
 *
 * @param[in]  path  From ESPResolve()
 *
 * @return     It, or NULL.
 */
static const AQROM *_FindBuiltIn(const char *path) {
    for (const AQROM *rom = espFiles;rom->name != NULL;rom++) {
        if (ESPHASFILE(rom) && strcasecmp(rom->name,path + 1) == 0) return rom;
    }
    return NULL;
}

// *******************************************************************************************
//
//                                           Files
//
// *******************************************************************************************

/**
 * @brief      Ask the network for something. There can only be one at a time, as the ESP32 does one
 *             message at a time.
 *
 * @return     ESP_LATER, or an error
 */
static int _Ask(NETACTION action,int n,const void *data,int size) {
    late = NETAsk(action,files[n].handle,data,size);
    lateFile = n;
    return (late == NULL) ? ESPERR_OTHER : ESP_LATER;
}

bool ESPIsLate(void) { return late != NULL; }

/**
 * @brief      The result of what returned ESP_LATER.
 *
 * @param[in]  wait    Wait for it
 * @param      result  What ESPOpen(), ESPRead() or ESPWrite() would have returned
 * @param      data    What was read goes here
 *
 * @return     false if it isn't known yet.
 */
bool ESPLateResult(bool wait,int *result,uint8_t *data) {
    if (wait) NETWait(late);
    if (!NETIsDone(late)) return false;
    *result = late->result;
    if (late->action == NET_OPEN && *result >= 0) {
        files[lateFile].open = true;files[lateFile].handle = *result;
        *result = lateFile;
    }
    if (late->action == NET_READ && *result > 0) memcpy(data,late->data,*result);
    NETForget(late);late = NULL;
    return true;
}

/**
 * @brief      OPEN
 *
 * @param[in]  flags  Bits 0-1 : 0 read, 1 write, 2 both ; and OPEN_ values
 * @param[in]  name   The name
 *
 * @return     File number, or an error
 */
int ESPOpen(int flags,const char *name) {
    ESPPLACE place;
    char path[ESP_PATH_SIZE];
    int n = 0;
    while (n < MAX_FILES && files[n].open) n++;
    if (n == MAX_FILES) return ESPERR_TOOMANY;
    int access = flags & 3;
    if (access == 3) return ESPERR_PARAMETER;
    if (!ESPResolve(name,&place,path)) return ESPERR_NOTFOUND;
    files[n].builtIn = NULL;files[n].isNetwork = false;
    if (place == PLACE_NETWORK) {
        bool isTCP = strncasecmp(path,"tcp://",6) == 0;                             // (Which ignores the flags)
        if (!isTCP && flags != 0) return ESPERR_OTHER;
        files[n].isNetwork = files[n].reads = files[n].writes = true;
        return _Ask(NET_OPEN,n,path,strlen(path) + 1);
    }
    if (place == PLACE_BUILTIN) {                                                   // These can only be read, whatever the flags.
        if ((files[n].builtIn = _FindBuiltIn(path)) == NULL) return ESPERR_NOTFOUND;
        files[n].open = files[n].reads = true;files[n].writes = false;files[n].position = 0;
        return n;
    }

    int mode = (access == 0) ? FSMODE_READ : (access == 1) ? FSMODE_WRITE : FSMODE_READ|FSMODE_WRITE;
    if (access != 0) {                                                              // Only if it is written to :
        if (flags & OPEN_APPEND) mode |= FSMODE_APPEND;                             // creating empties it too, so truncate
        else if (flags & OPEN_CREATE) mode |= (flags & OPEN_NEW) ? FSMODE_NEW : FSMODE_CREATE; // does nothing.
    }
    char full[ESP_FULL_SIZE];
    int32_t handle = FSOpenMode(ESPOnStorage(path,full),mode);
    if (handle < 0) return ESPMapError(handle);
    files[n].open = true;files[n].handle = handle;
    files[n].reads = (access != 1);files[n].writes = (access != 0);
    return n;
}

static bool _IsOpen(int n) { return n < MAX_FILES && files[n].open; }

int ESPClose(int n) {
    if (!_IsOpen(n)) return ESPERR_PARAMETER;
    files[n].open = false;
    if (files[n].builtIn != NULL) return 0;
    if (files[n].isNetwork) {                                                       // There is no need to wait for this.
        NETREQUEST *r = NETAsk(NET_CLOSE,files[n].handle,NULL,0);
        if (r != NULL) NETForget(r);
        return 0;
    }
    int32_t error = FSClose(files[n].handle);
    return (error < 0) ? ESPMapError(error) : 0;
}

/**
 * @return     How much was read : 0 at the end. Or an error
 */
int ESPRead(int n,uint8_t *data,int size) {
    if (!_IsOpen(n)) return ESPERR_PARAMETER;
    if (!files[n].reads) return ESPERR_OTHER;
    if (files[n].builtIn != NULL) {
        int left = files[n].builtIn->size - files[n].position;
        if (size > left) size = left;
        memcpy(data,files[n].builtIn->data + files[n].position,size);
        files[n].position += size;
        return size;
    }
    if (files[n].isNetwork) return _Ask(NET_READ,n,NULL,size);
    int32_t count = FSRead(files[n].handle,data,size);
    return (count < 0) ? ESPMapError(count) : count;
}

int ESPWrite(int n,const uint8_t *data,int size) {
    if (!_IsOpen(n)) return ESPERR_PARAMETER;
    if (!files[n].writes) return files[n].builtIn != NULL ? ESPERR_PROTECTED : ESPERR_OTHER;
    if (files[n].isNetwork) return _Ask(NET_WRITE,n,data,size);
    int32_t count = FSWrite(files[n].handle,(void *)data,size);
    return (count < 0) ? ESPMapError(count) : count;
}

int32_t ESPTell(int n) {
    if (!_IsOpen(n)) return ESPERR_PARAMETER;
    if (files[n].isNetwork) return ESPERR_OTHER;
    if (files[n].builtIn != NULL) return files[n].position;
    int32_t position = FSTell(files[n].handle);
    return (position < 0) ? ESPMapError(position) : position;
}

static int32_t _Size(int n) { return (files[n].builtIn != NULL) ? (int32_t)files[n].builtIn->size : FSSize(files[n].handle); }

/**
 * @brief      SEEK and LSEEK.
 *
 * @param[in]  n       File number
 * @param[in]  offset  How far
 * @param[in]  from    0 the start, 1 where it is, 2 the end
 *
 * @return     Where it is now, or an error
 */
int32_t ESPSeek(int n,int32_t offset,int from) {
    if (!_IsOpen(n) || from > 2) return ESPERR_PARAMETER;
    if (files[n].isNetwork) return ESPERR_OTHER;
    if (from == 1) offset += ESPTell(n);
    if (from == 2) offset += _Size(n);
    if (offset < 0) offset = 0;
    if (!files[n].writes && offset > _Size(n)) offset = _Size(n);                   // (Past the end makes one written to longer.)
    if (files[n].builtIn != NULL) return files[n].position = offset;
    int32_t error = FSSeek(files[n].handle,offset);
    return (error < 0) ? ESPMapError(error) : ESPTell(n);
}

/**
 * @brief      READLINE : read up to the end of a line, which isn't given.
 *
 * @param[in]  n     File number
 * @param      text  size characters
 * @param[in]  size  The most to read, and a 0
 *
 * @return     0, or an error
 */
int ESPReadLine(int n,char *text,int size) {
    if (!_IsOpen(n)) return ESPERR_PARAMETER;
    if (!files[n].reads || files[n].isNetwork) return ESPERR_OTHER;
    int32_t start = ESPTell(n);
    int count = (size > 1) ? ESPRead(n,(uint8_t *)text,size - 1) : 0;
    if (count < 0) return count;
    if (count == 0 && start >= _Size(n)) return ESPERR_EOF;
    text[count] = '\0';
    char *end = memchr(text,'\n',count);
    if (end != NULL) ESPSeek(n,start + (end - text) + 1,0);                         // The next line is next.
    text[strcspn(text,"\r\n")] = '\0';
    return 0;
}

/**
 * @brief      Close everything open.
 */
void ESPCloseAll(void) {
    if (late != NULL) { NETForget(late);late = NULL; }
    for (int i = 0;i < MAX_FILES;i++) if (files[i].open) ESPClose(i);
    ESPCloseDirectories();
}

/**
 * @brief      Close everything, and go back to the top directory.
 */
void ESPFilesReset(void) {
    ESPCloseAll();
    strcpy(currentPath,"/");currentPlace = PLACE_STORAGE;
}

// *******************************************************************************************
//
//                              Whole files, and the current directory
//
// *******************************************************************************************

/**
 * @brief      Find a name that must be on the storage, and not be the top directory.
 *
 * @return     0, or an error
 */
static int _StorageName(const char *name,char *path) {
    ESPPLACE place;
    if (!ESPResolve(name,&place,path)) return ESPERR_NOTFOUND;
    if (place != PLACE_STORAGE) return ESPERR_OTHER;
    return (path[1] == '\0') ? ESPERR_NOTFOUND : 0;
}

/**
 * @brief      DELETE : a file, or an empty directory.
 */
int ESPDelete(const char *name) {
    char path[ESP_PATH_SIZE],full[ESP_FULL_SIZE];
    int error = _StorageName(name,path);
    return (error != 0) ? error : ESPMapError(FSRemove(ESPOnStorage(path,full)));
}

int ESPRename(const char *oldName,const char *newName) {
    char oldPath[ESP_PATH_SIZE],newPath[ESP_PATH_SIZE],oldFull[ESP_FULL_SIZE],newFull[ESP_FULL_SIZE];
    int error = _StorageName(oldName,oldPath);
    if (error == 0) error = _StorageName(newName,newPath);
    if (error != 0 || strcmp(oldPath,newPath) == 0) return error;
    return ESPMapError(FSRename(ESPOnStorage(oldPath,oldFull),ESPOnStorage(newPath,newFull)));
}

int ESPMakeDirectory(const char *name) {
    char path[ESP_PATH_SIZE],full[ESP_FULL_SIZE];
    FSOBJECTINFO info;
    int error = _StorageName(name,path);
    if (error != 0) return error;
    ESPOnStorage(path,full);
    if (FSStatus(full,&info) == 0) return ESPERR_EXISTS;                            // (FSCreateDirectory() doesn't mind.)
    return ESPMapError(FSCreateDirectory(full));
}

/**
 * @brief      STAT
 *
 * @param[in]  name  The name
 * @param      info  Filled in. The top directory has no date.
 *
 * @return     0, or an error
 */
int ESPStatus(const char *name,FSOBJECTINFO *info) {
    ESPPLACE place;
    char path[ESP_PATH_SIZE];
    if (!ESPResolve(name,&place,path)) return ESPERR_NOTFOUND;
    if (place == PLACE_NETWORK) return ESPERR_OTHER;
    memset(info,0,sizeof(*info));
    if (path[1] == '\0') { info->isDirectory = true;return 0; }
    if (place == PLACE_BUILTIN) {
        const AQROM *rom = _FindBuiltIn(path);
        if (rom == NULL) return ESPERR_NOTFOUND;
        info->size = rom->size;info->date = rom->date;info->time = rom->time;
        return 0;
    }
    char full[ESP_FULL_SIZE];
    return ESPMapError(FSStatus(ESPOnStorage(path,full),info));
}

int ESPChangeDirectory(const char *name) {
    ESPPLACE place;
    FSOBJECTINFO info;
    char path[ESP_PATH_SIZE];
    int error = ESPStatus(name,&info);
    if (error != 0) return error;
    if (!info.isDirectory) return ESPERR_PARAMETER;
    ESPResolve(name,&place,path);
    strcpy(currentPath,path);currentPlace = place;
    return 0;
}

/**
 * @brief      GETCWD
 *
 * @param      text  ESP_PATH_SIZE + 5 characters
 */
void ESPGetDirectory(char *text) {
    sprintf(text,"/%s%s",currentPlace == PLACE_BUILTIN ? "esp:" : "",currentPath + 1);
}
