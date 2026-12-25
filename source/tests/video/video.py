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
#       Model is written from documents/development/hardware.md, not from the emulator : it is slow and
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
        self.ram = [0] * 16384
        self.scroll = (0,0)
        self.sprites = [(0,0,0,0)] * 64                                         # X, Y, pattern (9 bits), attributes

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
        rows,self.lineY = [],None
        for line in range(240):
            y = line - 16
            pixels = [colours[self.Pixel(x,y)] for x in range(640)]
            row = bytes(480) + b"".join(pixels[i * 2 // 3] for i in range(960)) + bytes(480)
            rows += [row] * 3
        return rows

    def Pattern(self,number,x,y,palette):                                       # One pixel of a tile or sprite
        b = self.ram[number * 32 + y * 4 + x // 2]
        return palette << 4 | (b & 15 if x & 1 else b >> 4)

    def Background(self,x,y):                                                   # x 0-319 : a palette entry, and priority
        mode = self.control & 6
        if mode == BITMAP1:
            colour = self.ram[0x2000 + y // 8 * 40 + x // 8]
            return 16 | (colour >> 4 if self.ram[y * 40 + x // 8] & (0x80 >> x % 8) else colour & 15),False
        if mode == BITMAP4:
            b = self.ram[y * 80 + x // 4]
            return 16 | (b & 15 if x & 2 else b >> 4),False
        mapX = (x + (self.scroll[0] if mode == TILES else self.scroll[0] & ~7)) & 511
        mapY = (y + self.scroll[1]) & 255
        at = (mapY // 8 * 64 + mapX // 8) * 2
        entry = self.ram[at] | self.ram[at + 1] << 8
        palette = entry >> 12 & 3
        if mode == 0:
            return palette << 4,False
        pixel = self.Pattern(entry & 511,7 - mapX % 8 if entry & 0x200 else mapX % 8,
                             7 - mapY % 8 if entry & 0x400 else mapY % 8,palette)
        return pixel,(entry & 0x4000) != 0 and (pixel & 15) != 0

    def Graphics(self,y):                                                       # A line of 320 palette entries
        line = [self.Background(x,y) for x in range(320)]
        if self.control & SPRITES:
            for sx,sy,pattern,attributes in self.sprites:
                height = 16 if attributes & 8 else 8
                row = (y - sy) & 255
                if not attributes & 0x80 or row >= height:
                    continue
                if attributes & 4:
                    row = height - 1 - row
                for i in range(8):
                    x = (sx + i) & 511
                    if x < 320:
                        pixel = self.Pattern(pattern ^ (row >> 3),7 - i if attributes & 2 else i,row & 7,attributes >> 4 & 3)
                        front = (attributes & 0x40) != 0
                        if pixel & 15 and (front or not line[x][1]):
                            line[x] = (pixel,front)
        return [entry for entry,_ in line]

    def Pixel(self,x,y):
        text = self.Text(x,y)
        if not 0 <= y < 200:
            return text
        if y != self.lineY:                                                     # Keep the line, as it is slow to make
            self.lineY,self.line = y,self.Graphics(y)
        graphics = self.line[x // 2]
        if not self.control & TEXT:
            return graphics
        if self.control & TEXTFRONT:
            return text if text else graphics
        return graphics if graphics & 15 else text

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
    if m.control & 0x1E:                                                        # Graphics : the video RAM, and all else
        control.WriteMemory(link,0x14,0,bytes(m.ram))
        Out(0xE1,m.scroll[0] & 255);Out(0xE2,m.scroll[0] >> 8);Out(0xE3,m.scroll[1])
        for i,(x,y,pattern,attributes) in enumerate(m.sprites if m.control & SPRITES else []):
            for port,value in enumerate((i,x & 255,x >> 8,y,pattern & 255,attributes | pattern >> 8)):
                Out(0xE4 + port,value)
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

def RandomGraphics(mode):                                                       # Its own colours, so any mistake shows
    m = Model()
    m.control = mode
    m.palette = random.sample(range(4096),64)
    m.font,m.text = Random(2048),[c if random.randrange(2) else c & random.choice((0x0F,0xF0,0)) for c in Random(4096)]
    m.ram = [b & random.choice((0xFF,0xFF,0x0F,0xF0,0)) for b in Random(16384)]  # Plenty of colour 0
    m.scroll = (random.randrange(512),random.randrange(256))
    return m

def RandomSprites(m,extra = 0):                                                 # Some off each edge, and some overlapping
    edges = [(-3,20),(-7,60),(505,90),(316,40),(319,100),(320,120),(100,250),(140,255),(150,197),(-4,252)]
    for i in range(64):
        x,y = edges[i] if i < len(edges) else (random.randrange(330),random.randrange(200)) if i < 40 else \
              (150 + random.randrange(40),80 + random.randrange(40))
        m.sprites[i] = (x & 511,y & 255,random.randrange(512),random.randrange(0,256,2) | (0x80 if i % 8 else 0) | extra)

def Tiles():
    for i,scroll in enumerate([(0,0),(1,0),(7,1),(8,8),(511,255),(200,60),(5,199)]):
        m = RandomGraphics(TILES)
        m.scroll = scroll
        Compare("tiles, scrolled by {0},{1}".format(*scroll),m)

def Bitmap1():
    for i in range(3):
        Compare("1 bit bitmap {0}".format(i),RandomGraphics(BITMAP1))           # (Scrolling must not matter.)

def Bitmap4():
    for i in range(3):
        Compare("4 bit bitmap {0}".format(i),RandomGraphics(BITMAP4))

def Sprites():
    for name,mode,extra in (("8 or 16 high",0,0),("over a bitmap",BITMAP4,0),("over the other",BITMAP1,0),("flipped",0,6),("16 high",0,8)):
        m = RandomGraphics(SPRITES|mode)
        RandomSprites(m,extra)
        Compare("sprites, " + name,m)

def Priority():                                                                 # Every mixture
    for text in (TEXT,TEXT|TEXTFRONT,TEXT|COLUMNS80,TEXT|TEXTFRONT|COLUMNS80,TEXTFRONT):
        for graphics in (TILES,SPRITES,TILES|SPRITES,BITMAP1|SPRITES,BITMAP4|SPRITES) + ((0,) if text & TEXTFRONT else ()):
            m = RandomGraphics(text|graphics)
            RandomSprites(m)
            Compare("priority, VCTRL ${0:02X}".format(text|graphics),m)

#
#       A program changes the character RAM in the middle of the picture, while core 1 is still
#       drawing : what is above must not change, and what is below must.
#
def Changes():
    global failed,passed
    m = Model()
    m.text = [0] * 1024 + [0x70] * 1024 + [0] * 2048                            # All character 0, white on black
    m.palette[0],m.palette[7] = 0,0xFFF
    for first,last in ((100,200),(17,40),(150,151)):
        Send(m)
        Out(0xF3,0x15)
        code = b""
        for line,data in ((first,0xFF),(last,0)):                               # IN A,(VLINE) : CP line : JR NZ : LD A,data
            code += bytes((0xDB,0xEC,0xFE,line,0x20,0xFA,0x3E,data))
            for row in range(8):                                                # LD ($C000+row),A
                code += bytes((0x32,row,0xC0))
        code += b"\x18" + bytes((256 - len(code) - 2,))
        control.WriteMemory(link,None,0x200,code)
        link.Command("SETREG","PC","200")
        link.Command("RUN","4");control.WaitFrames(link,10)
        picture = control.Picture(link)
        lit = [i for i in range(240) if picture[i * 3][640*3:640*3+3] == b"\xFF\xFF\xFF"]
        ok = lit and 0 <= lit[0] - first <= 2 and 0 <= lit[-1] + 1 - last <= 2 and len(lit) == lit[-1] - lit[0] + 1
        if not ok:
            print("FAIL changes at lines {0} and {1} : lit is {2}".format(first,last,(lit[0],lit[-1],len(lit)) if lit else "none"))
        passed,failed = passed + bool(ok),failed + (not ok)
        Out(0xF3,0x3F)
        link.Command("SETREG","PC","100")

PARTS = { "text40":Text40,"text80":Text80,"palette":Palette,"tiles":Tiles,"bitmap1":Bitmap1,"bitmap4":Bitmap4,
          "sprites":Sprites,"priority":Priority,"changes":Changes }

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
