#!/usr/bin/env python3
# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      machine.py
#       Purpose :   What belongs to the Aquarius+ in control.py.
#       Date :      27th December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
# *******************************************************************************************
#
#       control.py is the same in every emulator. The settings, and what they do, are at its start.
#
# *******************************************************************************************
# *******************************************************************************************

import re,sys,time
from control import *

NAME = "the Aquarius+"
GREETING = "AQPLUSCONTROL"
ROMS = "aquarius-plus"
HAS = "sound network regs load type joy screen menu"
FRAME_RATE = 60000 / 1001   # 59.94 frames a second
REGISTERS = ["AF","BC","DE","HL","IX","IY","SP","PC","AF'","BC'","DE'","HL'","I","R","IM","IFF"]
FLAGS = ("AF","SZ5H3PNC")
BARE_NONE = True
LOAD_AT = 0
TYPING = None
TYPE_AT_ONCE = 1000
MEMORIES = { "page":("PAGEREAD {0}","PAGEWRITE {0}","one of the 64 pages of 16K") }

CONTROLLER = { "down":0x01,"right":0x02,"up":0x04,"left":0x08,
               "k1":0x40,"k2":0x84,"k3":0xA0,"k4":0x20,"k5":0x82,"k6":0x81 }
PORT_NAMES = ["VCTRL","VSCRX_L","VSCRX_H","VSCRY","VSPRSEL","VSPRX_L","VSPRX_H","VSPRY","VSPRIDX","VSPRATTR",
              "VPALSEL","VPALDATA","VLINE","VIRQLINE","IRQMASK","IRQSTAT","BANK0","BANK1","BANK2","BANK3",
              "ESPCTRL","ESPDATA","PSG1DATA","PSG1ADDR","PSG2DATA","PSG2ADDR","KEYBUF","SYSCTRL","CASSETTE",
              "VSYNC","PRINTER","KEYBOARD"]
def ScreenText(link):
    columns,rows,data = link.Command("SCREEN").split()
    columns,data = int(columns,16),bytes.fromhex(data)
    return ["".join(chr(c) if 32 <= c < 127 else "." for c in data[i:i+columns]).rstrip() for i in range(0,len(data),columns)]

TYPED = { "return":0x0D,"esc":0x03,"backspace":0x08,"tab":0x09,"delete":0x7F,"insert":0x9D,"home":0x9B,"end":0x9A,
          "pageup":0x8A,"pagedown":0x8B,"up":0x8F,"down":0x9F,"left":0x9E,"right":0x8E }
TYPED.update({ "f{0}".format(i + 1):(0x80 if i < 8 else 0x88) + i for i in range(12) })
TYPED.update({ "ctrl-" + chr(97 + i):i + 1 for i in range(26) })
#
#       Wait for some text on the screen, or (None) for nothing on it to change for a time.
#
def WaitScreen(link,text,timeout,still = 0.5):
    end = time.time() + timeout
    last,since = None,time.time()
    while time.time() < end:
        now = ScreenText(link)
        if text is not None and any(text in line for line in now):
            return
        if now != last:
            last,since = now,time.time()
        elif text is None and time.time() - since > still:
            return
        time.sleep(0.05)
    raise ControlError("The screen did not have {0}".format(text) if text is not None else "The screen did not stop changing")

JOYSTICK = CONTROLLER

@Command("cart [name | -]","put in a cartridge from the storage, or take it out, and start again","media",(1,1))
def Cart(link,storage,words,args):
    link.Command("CARTRIDGE",*[ Hex(w.encode("latin-1")) for w in words if not TakenOut(w) ])
    link.Command("RESET","1","1")

@Command("tape [name | -]","what tape is in and where it is, or change it","media",(0,1))
def Tape(link,storage,words,args):
    at,_,name = link.Command("TAPE",*[ Given(w) for w in words ]).partition(" ")
    print("{0}, at {1}%".format(name,int(at,16)) if name else "nothing")

def Joystick(link,player,bits):                                                 # What is on the port : a 0 is pressed
    slanting = bin(bits & 0x0F).count("1") == 2                                 # (The disc has a line of its own for that.)
    link.Command("JOY",player,"{0:X}".format(0xFF & ~bits & ~(0x10 if slanting else 0)))

def ScreenLines(link):
    return ScreenText(link)

def TypeBytes(text):                                                            # {name} is a special key
    out = bytearray()
    for part in re.split(r"(\{[a-z0-9-]+\})",text.replace("\\n","\r").replace("\n","\r")):
        if part.startswith("{") and part.endswith("}") and part[1:-1] in TYPED:
            out.append(TYPED[part[1:-1]])
        else:
            out += part.encode("latin-1","replace")
    return bytes(out)

def Type(link,text,timeout):                                                    # (The tests' name for it.)
    TypeText(link,text,timeout)

@Command("ports","the ports $E0-$FF, not changed by reading them","memory")
def PortsCommand(link,storage,words,args):
    data = bytes.fromhex(link.Command("PORTS"))
    for row in range(8):
        print("   ".join("{0:02X} {1:<9} {2:02X}".format(0xE0 + i,PORT_NAMES[i],data[i]) for i in range(row,32,8)))

@Command("out <port> <byte>","write a port","memory",words = (2,2))
def OutCommand(link,storage,words,args):
    link.Command("OUT","{0:X}".format(Number(words[0])),"{0:X}".format(Number(words[1])))

@Command("test <local>","run a test program (source/tests/machine) from page 32, show what it prints, and go back to the ROMs. The exit code is its.",words = (1,1))
def TestCommand(link,storage,words,args):
    data = open(words[0],"rb").read()
    data += bytes(-len(data) % 0x4000)                                      # (The rest of its last page is 0.)
    link.Command("PAUSE")
    for n in range(0,len(data),0x4000):
        WriteMemory(link,0,data[n:n+0x4000],"PAGEWRITE {0:X}".format(0x20 + n // 0x4000))
    link.Command("TEST","1")
    link.Command("RESUME")
    end = time.time() + args.timeout
    while True:
        reply = link.Command("TEST","2").split()
        if reply[0] != "-" or time.time() > end:
            break
        time.sleep(0.1)
    link.Command("TEST","0")
    if len(reply) > 1:
        print(bytes.fromhex(reply[1]).decode("latin-1").replace("\r","").rstrip())
    if reply[0] == "-":
        raise ControlError("The test did not end")
    print("Exit code {0}".format(int(reply[0],16)))
    sys.exit(int(reply[0],16))
