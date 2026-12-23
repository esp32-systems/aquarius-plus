// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      http.c
//      Purpose :   http:// and https:// on the board.
//      Date :      23rd December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#include "network_module_local.h"

void *NETHttpOpen(const char *url,int *error) { *error = NETERR_OTHER;return NULL; }
int NETHttpRead(void *handle,uint8_t *data,int size) { return NETERR_OTHER; }
void NETHttpClose(void *handle) {}
