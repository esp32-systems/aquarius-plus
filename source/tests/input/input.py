#!/usr/bin/env python3
# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      input.py   
#       Purpose :   Tests the hand controllers, gamepads and mouse, on the PC or board.
#       Date :      23rd December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
# *******************************************************************************************
#
#       input.py [-r] [part ...]
#
#       It pretends that pads and a mouse are plugged in : their descriptors and reports go in
#       where the USB's do. Then it asks the ESP32, and reads the AY's ports, as programs do.
#       -r is the PC's emulator, run with -control ; without it, the board, with one real pad
#       plugged in at most (it is player 1, so the pretend one is player 2). The parts are in PARTS, at the end ; with none given, all of them.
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

A,B,X,Y,VIEW,GUIDE,MENU,LS,RS,LB,RB,UP,DOWN,LEFT,RIGHT,SHARE = [1 << i for i in range(16)]

def Report(kind,name,data = b""):
    link.Command("REPORT",kind,"{0:X}".format(name),control.Hex(bytes(data)))

def ESP(*data):
    return bytes.fromhex(link.Command("ESP32",control.Hex(bytes(data))))

def Signed(b):
    return b - 256 if b > 127 else b

player = 0                                                                      # Which the pretend pad is

def Find():                                                                     # Work that out.
    global player
    Report("D",0x12345678,Pads([0x30,0x31,0x32,0x35]))
    Send(0x12345678,1,8,[128] * 4)
    player = 0 if ESP(0x0E,0)[7] == Y else 1
    Report("U",0x12345678)

def Pad(n = None):                                                               # Left stick, right, triggers, buttons
    d = ESP(0x0E,player if n is None else n)
    return [d[0]] + [Signed(b) for b in d[1:5]] + [d[5],d[6],d[7] | d[8] << 8]

def Hand(n = None):                                                              # 1 bits for pressed
    time.sleep(0.03)
    link.Command("OUT","F7","EF"[player if n is None else n])
    return 255 - int(link.Command("IN","F6"),16)

def Pads(axes,simulation = False):                                              # A descriptor : 16 buttons, a hat, and these
    d = [5,1,9,5,0xA1,1, 5,9,0x19,1,0x29,16,0x15,0,0x25,1,0x75,1,0x95,16,0x81,2,
         5,1,9,0x39,0x15,0,0x25,7,0x75,4,0x95,1,0x81,0x42, 0x95,1,0x81,3,
         0x15,0,0x26,0xFF,0,0x75,8,0x95,1]
    for a in axes:
        d += [9,a,0x81,2]
    return d + ([5,2,9,0xC5,0x81,2,9,0xC4,0x81,2] if simulation else []) + [0xC0]

def Send(name,buttons,hat,axes):
    Report("G",name,[buttons & 255,buttons >> 8,hat] + axes)

NUMBERS = { 1:Y,2:B,3:A,4:X,5:LB,6:RB,9:VIEW,10:MENU,11:LS,12:RS,13:GUIDE,14:SHARE }    # The usual ones
HATS = [UP,UP|RIGHT,RIGHT,DOWN|RIGHT,DOWN,DOWN|LEFT,LEFT,UP|LEFT,0]

def Gamepads():
    Check("no pad",Pad(),[0,0,0,0,0,0,0,0])
    Check("pad 2 can't be",ESP(0x0E,2)[0],0xFF)
    name = 0x12345678                                                           # A cheap pad : X Y Z Rz, buttons 7 and 8 triggers
    Report("D",name,Pads([0x30,0x31,0x32,0x35]))
    Send(name,0,8,[128,127,128,127])
    Check("centred",Pad(),[0,0,0,0,0,0,0,0])
    for n,value in NUMBERS.items():
        Send(name,1 << (n - 1),8,[128] * 4)
        Check("button {0}".format(n),Pad(),[0,0,0,0,0,0,0,value])
    for i,value in enumerate(HATS):
        Send(name,0,i,[128] * 4)
        Check("hat {0}".format(i),Pad()[7],value)
    Send(name,0x40,8,[0,255,255,0])
    Check("sticks, and trigger 7",Pad(),[0,-128,127,127,-128,255,0,0])
    Send(name,0x80,8,[64,128,192,128])
    Check("half way, and trigger 8",Pad(),[0,-64,0,64,0,0,255,0])
    Check("it isn't the other",Pad(1 - player),[0,0,0,0,0,0,0,0])
    Report("U",name)
    Check("unplugged",Pad(),[0,0,0,0,0,0,0,0])
    Report("D",name,Pads([0x30,0x31,0x33,0x34,0x32,0x35]))                      # As Xbox pads : Rx Ry the stick, Z Rz triggers
    Send(name,0,8,[128,128,0,255,100,200])
    Check("Rx, Ry, Z, Rz",Pad(),[0,0,0,-128,127,100,200,0])
    Report("U",name)
    Report("D",name,Pads([0x30,0x31,0x32,0x35],True))                           # Brake and accelerator for triggers
    Send(name,0,8,[128,128,255,0,30,90])
    Check("brake, accelerator",Pad(),[0,0,0,127,-128,30,90,0])
    Report("U",name)
    name = 0x054C0CE6                                                           # Sony's : Rx Ry are the triggers
    Report("D",name,Pads([0x30,0x31,0x32,0x35,0x33,0x34]))
    Send(name,2,8,[128,128,0,255,100,200])                                      # Cross
    Check("DualSense",Pad(),[0,0,0,-128,127,100,200,A])
    Report("U",name)
    name = 0x081FE401                                                           # The SNES style pad, its own driver
    Report("D",name,[5,1])
    Report("G",name,[0,255,0,0,0,0x40])
    Check("SNES style",Pad(),[0,0,0,0,0,0,0,A|LEFT|DOWN])
    for bit,wanted in ((1,LB),(2,RB),(0x10,VIEW),(0x20,MENU)):
        Report("G",name,[127,127,0,0,0,0,bit,0])
        Check("SNES style, {0:X}".format(bit),Pad(),[0,0,0,0,0,0,0,wanted])
    Report("U",name)

K = [0x40,0x84,0xA0,0x20,0x82,0x81]                                             # K1 to K6
RIGHTBIT,DOWNBIT,LEFTBIT,UPBIT,DIAGONAL = 2,1,8,4,16

def Discs():
    import math
    Check("nothing",Hand(),0)
    name = 0x12345678
    Report("D",name,Pads([0x30,0x31,0x32,0x35]));Report("D",name + 1,Pads([0x30,0x31,0x32,0x35]))
    Report("U",name + 1)                                                        # (The same device number : only one is left)
    Report("D",name,Pads([0x30,0x31,0x32,0x35]))
    eight = [UPBIT,UPBIT|RIGHTBIT|DIAGONAL,RIGHTBIT,DOWNBIT|RIGHTBIT|DIAGONAL,DOWNBIT,DOWNBIT|LEFTBIT|DIAGONAL,LEFTBIT,UPBIT|LEFTBIT|DIAGONAL,0]
    for i,wanted in enumerate(eight):
        Send(name,0,i,[128] * 4)
        Check("D-pad {0}".format(i),Hand(),wanted)
    sixteen = [0x02,0x12,0x13,0x03,0x01,0x11,0x19,0x09,0x08,0x18,0x1C,0x0C,0x04,0x14,0x16,0x06]
    for i,wanted in enumerate(sixteen):
        for off in (-8,0,8):                                                    # Not quite at the edges of each 22.5
            a = math.radians(i * 22.5 + off)
            Send(name,0,8,[int(128 + 110 * math.cos(a)),int(128 + 110 * math.sin(a)),128,128])
            Check("stick {0} {1:+}".format(i,off),Hand(),wanted)
    Send(name,0,8,[128 + 40,128,128,128])
    Check("not far enough",Hand(),0)
    for i,n in enumerate((3,2,4,1,5,6)):                                        # A B X Y LB RB
        Send(name,1 << (n - 1),2,[128] * 4)
        Check("K{0}, with right".format(i + 1),Hand(),K[i] | RIGHTBIT)
    Check("the other",Hand(1 - player),0)
    Report("U",name)
    Check("unplugged",Hand(),0)
    link.Command("KEYSJOY","1")                                                 # The keyboard
    link.Command("OUT","FA","0")
    Keys = lambda *names: link.Command("KEYS","0",*([control.Hex(bytes(control.KEYS[n] for n in names))] if names else []))
    for names,wanted in ((("up",),UPBIT),(("up","right"),UPBIT|RIGHTBIT|DIAGONAL),(("down","left"),DOWNBIT|LEFTBIT|DIAGONAL),(("left","right"),0),
                         (("insert",),K[0]),(("home",),K[1]),(("pageup",),K[2]),(("delete",),K[3]),(("end",),K[4]),(("pagedown","left"),K[5]|LEFTBIT)):
        Keys(*names)
        Check("keys " + "+".join(names),Hand(0),wanted)
    Check("they aren't typed",int(link.Command("IN","FA"),16),0)
    Keys("up");link.Command("KEYSJOY","0");Keys()
    Check("let go after",Hand(0),0)
    Keys("up");Keys()
    Check("typed again",int(link.Command("IN","FA"),16),0x8F)

def Mouse():
    def Move(x,y,wheel = 0,buttons = 0):
        Report("M",0,[x & 255,x >> 8 & 255,y & 255,y >> 8 & 255,wheel & 255,wheel >> 8 & 255] + [buttons >> i & 1 for i in range(3)])
        d = ESP(0x0C)
        return [d[0],d[1] | d[2] << 8,d[3],d[4],Signed(d[5])]
    Move(-9999,-9999)
    Check("top left",Move(0,0),[0,0,0,0,0])
    Check("moves by quarters",Move(400,200),[0,100,50,0,0])
    Move(1,0);Move(1,0);Move(1,0)
    Check("small ones add up",Move(1,0),[0,101,50,0,0])
    Check("bottom right",Move(9999,9999),[0,319,199,0,0])
    Check("back at once",Move(-4,-4),[0,318,198,0,0])
    Check("wheel",Move(0,0,-3),[0,318,198,0,-3])
    Check("the wheel is cleared",Move(0,0),[0,318,198,0,0])
    for i,wanted in enumerate((1,4,2)):                                         # Left, middle, right
        Check("button {0}".format(i),Move(0,0,0,1 << i)[3],wanted)
    Move(0,0)

PARTS = { "gamepads":Gamepads,"discs":Discs,"mouse":Mouse }

def Main():
    global link
    args = sys.argv[1:]
    link = control.Link(control.RUNTIME_PORT if "-r" in args else control.DEFAULT_PORT,False)
    try:
        link.Command("PAUSE");link.Command("RESET","1")
        Find()
        for part in [a for a in args if a != "-r"] or PARTS:
            PARTS[part]()
        link.Command("RESET","1");link.Command("RESUME")
    finally:
        link.Close()
    print("Input : {0} passed, {1} failed".format(passed,failed))
    return 1 if failed or not passed else 0

if __name__ == "__main__":
    sys.exit(Main())
