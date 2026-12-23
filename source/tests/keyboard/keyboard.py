#!/usr/bin/env python3
# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      keyboard.py
#       Purpose :   Tests the key matrix and the keyboard buffer, on the PC or the board.
#       Date :      23rd December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
# *******************************************************************************************
#
#       keyboard.py [-r] [part ...]
#
#       Keys are pressed by control.py's link, and the ports read as the Z80 does. -r is the
#       PC's emulator, run with -control ; without it, the board (leave its keyboard alone).
#       The parts are in PARTS, at the end ; with none given, all of them.
#
import os,sys,time
sys.path.insert(0,os.path.join(os.path.dirname(os.path.abspath(__file__)),"../../scripts"))
import control

link = None
failed = passed = 0

def Check(name,got,wanted):
    global failed,passed
    if got == wanted:
        passed += 1
    else:
        failed += 1
        print("FAIL {0} : {1} not {2}".format(name,got,wanted))

def Hold(*names):                                                               # Those named, or USB codes, and no others
    modifiers,codes = 0,[]
    for n in names:
        if n in control.MODIFIERS:
            modifiers |= control.MODIFIERS[n]
        else:
            codes.append(n if isinstance(n,int) else control.KEYS[n])
    link.Command("KEYS","{0:X}".format(modifiers),*([control.Hex(bytes(codes))] if codes else []))

def In(port,count = 1):
    return bytes.fromhex(link.Command("IN","{0:X}".format(port),"{0:X}".format(count)))

def Rows():                                                                     # Each row's byte
    return [In(((0xFF ^ (1 << r)) << 8) | 0xFF)[0] for r in range(8)]

MENU = 0x65
MATRIX = [["=","backspace","'","return",";",".","insert","delete"],["-","/","0","p","l",",","up","right"],
          ["9","o","k","m","n","j","left","down"],["8","i","7","u","h","b","home","end"],
          ["6","y","g","v","c","f","pageup","pagedown"],["5","t","4","r","d","x","pause",None],
          ["3","e","s","z","space","a",MENU,"tab"],["2","w","1","q","shift","ctrl","alt","win"]]

def Matrix():
    Hold()
    Check("no keys",Rows(),[0xFF] * 8)
    for r in range(8):
        for b in range(8):
            if MATRIX[r][b] is None:                                            # (Print Screen, which is the menu's)
                continue
            Hold(MATRIX[r][b])
            Check("key {0}".format(MATRIX[r][b]),Rows(),[0xFF ^ (1 << b) if i == r else 0xFF for i in range(8)])
    for key,b in (("rshift",4),("rctrl",5),("altgr",6)):
        Hold(key)
        Check("key " + key,Rows()[7],0xFF ^ (1 << b))
    Hold("esc")                                                                 # As CTRL-C
    Check("Escape",Rows(),[0xFF,0xFF,0xFF,0xFF,0xEF,0xFF,0xFF,0xDF])
    Hold("shift","a","=")
    Check("three keys",Rows(),[0xFE,0xFF,0xFF,0xFF,0xFF,0xFF,0xDF,0xEF])
    Check("all rows at once",In(0x00FF)[0],0xCE)
    Check("no rows",In(0xFFFF)[0],0xFF)
    Hold("f1")
    Check("one that isn't in it",Rows(),[0xFF] * 8)
    Hold()

PLAIN = "abcdefghijklmnopqrstuvwxyz1234567890-=[]\\;'`,./"
SHIFTED = 'ABCDEFGHIJKLMNOPQRSTUVWXYZ!@#$%^&*()_+{}|:"~<>?'

def Typed(*names):                                                              # Press and let go : what it gives
    Hold(*names);Hold()
    return list(In(0xFA,3))

def Buffer():
    Send = lambda mode: link.Command("ESP32","08{0:02X}".format(mode))
    Send(3)
    link.Command("OUT","FA","0")
    Check("empty",In(0xFA)[0],0)
    for a,b in zip(PLAIN,SHIFTED):
        Check(a,Typed(a),[ord(a),0,0])
        Check("SHIFT " + a,Typed("shift",a),[ord(b),0,0])
    for name,code in (("return",13),("esc",3),("backspace",8),("tab",9),("space",32),("delete",127),("insert",0x9D),("home",0x9B),
                      ("end",0x9A),("pageup",0x8A),("pagedown",0x8B),("right",0x8E),("left",0x9E),("down",0x9F),("up",0x8F),
                      ("pause",0x89),("f1",0x80),("f8",0x87),("f9",0x90),("f12",0x93),(0x59,0x31),(0x63,0x2E),(0x58,13)):
        Check(name,Typed(name),[code,0,0])
    Check("SHIFT Tab",Typed("shift","tab"),[0x8C,0,0])
    for c in "acz":
        Check("CTRL " + c,Typed("ctrl",c),[ord(c) - 96,0,0])
    Check("CTRL [",Typed("rctrl","["),[27,0,0])
    Check("CTRL @",Typed("ctrl","shift","2"),[128,0,0])
    Typed("caps")
    Check("Caps Lock a",Typed("a"),[65,0,0])
    Check("Caps Lock SHIFT a",Typed("shift","a"),[97,0,0])
    Check("Caps Lock 1",Typed("1"),[49,0,0])
    Typed("caps")
    for c in "abcdefghijklmnopqrst":
        Hold(c)
    Hold()
    Check("full",In(0xFA,17),b"abcdefghijklmno\0\0")
    Hold("a");Hold();link.Command("OUT","FA","0")
    Check("cleared",In(0xFA)[0],0)
    Hold("a");Hold("a","b")
    Check("a second key",list(In(0xFA,3)),[97,98,0])
    link.Command("RESUME")
    link.Command("OUT","FA","0");Hold("x");time.sleep(0.9);Hold()
    link.Command("PAUSE")
    Check("no repeat",len(In(0xFA,16).rstrip(b"\0")),1)

def Repeat():                                                                   # 480ms, then every 48
    link.Command("ESP32","0807")
    link.Command("OUT","FA","0")
    Hold("x");time.sleep(0.4)
    Check("before it repeats",list(In(0xFA,3)),[120,0,0])
    time.sleep(0.6)
    count = len(In(0xFA,16).rstrip(b"\0"))
    Hold()
    Check("repeats in a second ({0})".format(count),8 <= count <= 14,True)
    link.Command("OUT","FA","0");time.sleep(0.6)
    Check("it stops",In(0xFA)[0],0)
    link.Command("ESP32","0803")

PARTS = { "matrix":Matrix,"buffer":Buffer,"repeat":Repeat }

def Main():
    global link
    args = sys.argv[1:]
    link = control.Link(control.RUNTIME_PORT if "-r" in args else control.DEFAULT_PORT,False)
    try:
        link.Command("PAUSE");link.Command("RESET","1")
        for part in [a for a in args if a != "-r"] or PARTS:
            PARTS[part]()
        link.Command("RESET","1");link.Command("RESUME")
    finally:
        link.Close()
    print("Keyboard : {0} passed, {1} failed".format(passed,failed))
    return 1 if failed or not passed else 0

if __name__ == "__main__":
    sys.exit(Main())
