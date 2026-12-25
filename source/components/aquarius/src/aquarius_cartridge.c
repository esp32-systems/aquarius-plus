// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      aquarius_cartridge.c
//      Purpose :   Cartridges, from files on the storage.
//      Date :      25th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "aquarius_module.h"
#include "storage_module.h"

#define CART_MAX        (0x10000)

static char cartridgeName[37] = "";                                                 // What is in it, "" for none

/**
 * @brief      Put in a cartridge from the storage, or take it out.
 *
 * @param[in]  name  The file, or NULL for none
 *
 * @return     NULL, or why it can't be. It needs AQRestart(true) to be used.
 */
const char *AQLoadCartridge(const char *name) {
    cartridgeName[0] = '\0';
    if (name == NULL) { AQSetCartridge(NULL,0);return NULL; }
    FSOBJECTINFO info;
    if (FSStatus((char *)name,&info) != 0 || info.isDirectory) return "It can't be read";
    if (info.size == 0 || info.size > CART_MAX) return "It isn't a cartridge (64K at most)";
    uint8_t *data = malloc(info.size);
    if (data == NULL) return "There is no memory for it";
    int32_t h = FSOpenMode((char *)name,FSMODE_READ);
    bool ok = h >= 0 && FSRead(h,data,info.size) == (int32_t)info.size;
    if (h >= 0) FSClose(h);
    if (ok) {
        AQSetCartridge(data,info.size);
        const char *slash = strrchr(name,'/');
        snprintf(cartridgeName,sizeof(cartridgeName),"%s",slash == NULL ? name : slash + 1);
    }
    free(data);
    return ok ? NULL : "It can't be read";
}

const char *AQGetCartridgeName(void) { return cartridgeName; }
