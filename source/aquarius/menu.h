// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      menu.h
//      Purpose :   The menu, and the settings it changes.
//      Date :      25th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once

#include "aquarius_module.h"

#define MEN_COLUMNS     (36)
#define MEN_ROWS        (18)

//
//      menu.c
//
void MENInitialise(const AQROM *roms);                                              // For its font
void MENOpen(void);
void MENClose(void);
bool MENIsOpen(void);                                                               // The Aquarius+ is stopped.
bool MENUpdate(void);                                                               // Call it all the time : true if it is open
bool MENKey(uint8_t code);                                                          // One has gone down : true if it is the menu's
const char *MENGetText(int row);                                                    // What it shows (control.py)
int MENGetSelected(void);                                                           // The row chosen

//
//      settings.c
//
void SETLoad(void);
bool SETSave(void);                                                                 // false : they can't be
