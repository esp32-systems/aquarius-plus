// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      connection.c
//      Purpose :   The network, on the PC : the PC's own.
//      Date :      23rd December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#include "network_module_local.h"

void NETInitialise(void) {}
NETSTATE NETGetState(void) { return NET_READY; }
const char *NETGetAddress(void) { return "This computer's"; }
bool NETWaitReady(void) { return true; }
