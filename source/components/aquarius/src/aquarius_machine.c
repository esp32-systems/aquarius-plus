// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      aquarius_machine.c
//      Purpose :   The Aquarius+ : an empty machine, a Z80 with nothing connected.
//      Date :      23rd December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#include "aquarius_module.h"
#include "z80_module.h"
#ifdef CPU_DEBUGGER
#include "z80_debugger.h"
#endif

static uint8_t _Nothing(uint16_t address) {                                         // A NOP everywhere
    return 0x00;
}

#define Z80_READ(a)         _Nothing(a)
#define Z80_FETCH(a)        _Nothing(a)
#define Z80_WRITE(a,d)      { }
#define Z80_IN(p)           (0xFF)
#define Z80_OUT(p,d)        { }
#include "z80_execute.h"

#ifdef CPU_DEBUGGER
int Z80Execute(int cycles) { return DBGExecute(cycles); }
#else
int Z80Execute(int cycles) { return Z80ExecuteInstructions(cycles); }
#endif

bool AQInitialise(const AQROM *roms) {
    #ifdef CPU_DEBUGGER
    DBGSetMachine(_Nothing,NULL,Z80Reset);
    #endif
    Z80Reset();
    return true;
}

void AQRunFrame(bool skipDrawing) {
    Z80Execute(59719);
}
