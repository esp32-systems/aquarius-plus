#!/usr/bin/env python3
# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      video.py
#       Purpose :   Tests the video, on the PC or the board, against a model of it here.
#       Date :      23rd December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
# *******************************************************************************************
#
#       video.py [-r] [part ...]
#
#       The memory and registers are filled with random things, a frame is run, and the display
#       is read back and compared, pixel by pixel, with what Model makes from the same things.
#       Model is written from documents/hardware.md, not from the emulator : it is slow and
#       simple. -r is the PC's emulator, run with -control ; without it, the board.
#
#       A part is one of PARTS, below ; with none given, all of them. If a picture is wrong,
#       it and what it should be are saved as wrong.png and right.png.
#
import os,random,sys
sys.path.insert(0,os.path.join(os.path.dirname(os.path.abspath(__file__)),"../../scripts"))
import control

TEXT,TILES,BITMAP1,BITMAP4,SPRITES,TEXTFRONT,REMAP,COLUMNS80,PAGE2 = 1,2,4,6,8,0x10,0x20,0x40,0x80
PALETTE = [int(c,16) for c in "111 F11 1F1 FF1 22E F1F 3CC FFF CCC 3BB C2C 419 FF7 2D4 B22 333".split()] * 4

# *******************************************************************************************
#
#                                           The model
#
# *******************************************************************************************

class Model:
    def __init__(self):
        self.control = TEXT
        self.text = [0] * 4096                                                  # Characters then colours, as in 80 columns
        self.font = [0] * 2048
        self.palette = list(PALETTE)

    def Text(self,x,y):                                                         # x 0-639, y -16 to 223 : a palette entry
        if not self.control & TEXT:
            return 0
        columns = 80 if self.control & COLUMNS80 else 40
        inside = 0 <= y < 200
        if columns == 80:
            address = (y // 8) * 80 + x // 8 if inside else 0x7FF if self.control & REMAP else 0
            colour = self.text[2048 + address]
            bit = x % 8
            code = self.text[address]
        else:                                                                   # Page 2 is the second half of each.
            address = (y // 8) * 40 + x // 16 if inside else 0x3FF if self.control & REMAP else 0
            page = 2048 if self.control & PAGE2 else 0
            code,colour = self.text[page + address],self.text[page + 1024 + address]
            bit = x % 16 // 2
        return colour >> 4 if self.font[code * 8 + y % 8] & (0x80 >> bit) else colour & 15

    def Colour(self,entry):
        c = self.palette[entry]
        return bytes(((c >> 8) * 17,(c >> 4 & 15) * 17,(c & 15) * 17))

    def Rows(self):                                                             # As control.Picture()'s
        colours = [self.Colour(i) for i in range(64)]
        rows = []
        for line in range(240):
            y = line - 16
            pixels = [colours[self.Pixel(x,y)] for x in range(640)]
            row = bytes(480) + b"".join(pixels[i * 2 // 3] for i in range(960)) + bytes(480)
            rows += [row] * 3
        return rows

    def Pixel(self,x,y):
        return self.Text(x,y)

# *******************************************************************************************
#
#                                         The emulator
#
# *******************************************************************************************

link = None
failed = passed = 0

def Out(port,value):
    link.Command("OUT","{0:X}".format(port),"{0:X}".format(value))

def Start():                                                                    # The Z80 loops, out of the way.
    link.Command("PAUSE")
    link.Command("RESET","1")
    link.Command("OUT","FB","0")
    Out(0xF0,0x20 | 0x40)                                                       # RAM, with the text over it
    control.WriteMemory(link,None,0x100,b"\xF3\x18\xFE")                        # DI, and JR to itself
    link.Command("SETREG","PC","100")

def Send(m):                                                                    # Give the emulator what the model has.
    control.WriteMemory(link,0x15,0,bytes(m.font))
    if m.control & COLUMNS80:                                                   # Characters, then colours
        for half in (0,1):
            Out(0xE0,COLUMNS80 | (PAGE2 if half else 0))
            control.WriteMemory(link,None,0x3000,bytes(m.text[half * 2048:half * 2048 + 2048]))
    else:                                                                       # Each page
        for half in (0,1):
            Out(0xE0,PAGE2 if half else 0)
            control.WriteMemory(link,None,0x3000,bytes(m.text[half * 2048:half * 2048 + 2048]))
    for i,c in enumerate(m.palette):
        Out(0xEA,i * 2);Out(0xEB,c & 255)
        Out(0xEA,i * 2 + 1);Out(0xEB,c >> 8)
    Out(0xE0,m.control)

def Compare(name,m):
    global failed,passed
    Send(m)
    link.Command("RUN","3")
    control.WaitFrames(link,10)
    got,wanted = control.Picture(link),m.Rows()
    if got == wanted:
        passed += 1
        return
    failed += 1
    y = next(i for i in range(720) if got[i] != wanted[i])
    x = next(i for i in range(1280) if got[y][i*3:i*3+3] != wanted[y][i*3:i*3+3])
    print("FAIL {0} : {1} lines wrong, the first at {2},{3} : {4} not {5}".format(name,sum(a != b for a,b in zip(got,wanted)),
          x,y,got[y][x*3:x*3+3].hex(),wanted[y][x*3:x*3+3].hex()))
    control.SavePNG("wrong.png",got);control.SavePNG("right.png",wanted)

# *******************************************************************************************
#
#                                           The parts
#
# *******************************************************************************************

def Random(n):
    return [random.randrange(256) for _ in range(n)]

def RandomText(name,modes):
    for mode in modes:
        m = Model()
        m.control,m.text,m.font = mode,Random(4096),Random(2048)
        Compare("{0}, VCTRL ${1:02X}".format(name,mode),m)

def Text40():
    RandomText("40 columns",(TEXT,TEXT|PAGE2,TEXT|REMAP,TEXT|PAGE2|REMAP,0))

def Text80():                                                                   # (The page bit doesn't change what shows.)
    c = TEXT|COLUMNS80
    RandomText("80 columns",(c,c|PAGE2,c|REMAP))

def Palette():
    global failed,passed
    link.Command("RESET","1")                                                   # As it starts
    got = []
    for i in range(128):
        Out(0xEA,i)
        got.append(bytes.fromhex(link.Command("PORTS"))[0x0B])
    ok = [got[i*2] | (got[i*2+1] << 8) for i in range(64)] == PALETTE
    print("" if ok else "FAIL the palette at reset\n",end = "")
    passed,failed = passed + ok,failed + (not ok)
    Start()
    for i in range(3):
        m = Model()
        m.text,m.font,m.palette = Random(4096),Random(2048),[random.randrange(4096) for _ in range(64)]
        Compare("random palette {0}".format(i),m)

PARTS = { "text40":Text40,"text80":Text80,"palette":Palette }

def Main():
    global link
    args = sys.argv[1:]
    random.seed(1)                                                              # The same every time
    link = control.Link(control.RUNTIME_PORT if "-r" in args else control.DEFAULT_PORT,False)
    try:
        Start()
        for part in [a for a in args if a != "-r"] or PARTS:
            PARTS[part]()
        link.Command("RESET","1");link.Command("RESUME")
    finally:
        link.Close()
    print("Video : {0} passed, {1} failed".format(passed,failed))
    return 1 if failed or not passed else 0

if __name__ == "__main__":
    sys.exit(Main())
