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

static bool isOn = true;

void NETInitialise(void) {}
void NETSetOn(bool on) { isOn = on; }
bool NETIsOn(void) { return isOn; }
NETSTATE NETGetState(void) { return isOn ? NET_READY : NET_OFF; }
const char *NETGetAddress(void) { return isOn ? "This computer's" : ""; }
bool NETWaitReady(void) { return isOn; }
