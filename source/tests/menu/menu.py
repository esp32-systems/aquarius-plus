#!/usr/bin/env python3
# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      menu.py    
#       Purpose :   Tests the menu, on the PC or the board.                            
#       Date :      23rd December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
# *******************************************************************************************
#
#
#       menu.py [-r] [part ...]
#
#       It presses keys, and looks at what the menu shows and what the machine then does. -r is
#       the PC's emulator, run with -control ; without it, the board. The parts are in PARTS, at
#       the end ; with none given, all of them.
#       "save", starting it again, then "kept" tests that the settings are kept.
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

def Press(*names):
    for name in names:
        control.PressKeys(link,name,0.03)

def Menu():                                                                     # The row chosen, and the text. None : closed
    reply = link.Command("MENU").split()
    if not reply:
        return None
    text = bytes.fromhex(reply[1]).decode("latin-1")
    return int(reply[0],16),[text[i:i + 36].rstrip() for i in range(0,len(text),36)]

def Open(item = None):                                                          # Open it, and go to an item
    if Menu() is None:
        Press("ctrl+f11")
    for i in range(20):
        row,text = Menu()
        if item is None or text[row].strip().startswith(item):
            return
        Press("down")
    raise control.ControlError("The menu has no " + item)

def Value(item):                                                                # What an item says
    return [t.strip()[len(item):].strip() for t in Menu()[1] if t.strip().startswith(item)][0]

def Frames():
    return control.Stats(link)[3]

def Resets():
    link.Command("RESET","1");link.Command("RESUME")
    Check("closed",Menu(),None)
    Press("ctrl+f11")
    Check("open",Menu() is not None,True)
    a = Frames();time.sleep(0.3)
    Check("the machine is stopped",Frames(),a)
    top = Menu()[0]
    Press("up");bottom = Menu()[0];Press("down")
    Check("round, both ways",(bottom > top,Menu()[0]),(True,top))
    Press("esc")
    Check("ESC closes it",Menu(),None)
    time.sleep(0.2)
    Check("the machine runs",Frames() > a,True)
    Press("ctrl+f11");Press("ctrl+f11")
    Check("Ctrl-F11 closes it",Menu(),None)
    control.WaitScreen(link,"RETURN key",15)
    link.Command("PAUSE");link.Command("OUT","FA","0");Press("ctrl+f11")
    link.Command("KEYS","0",control.Hex(bytes([control.KEYS["z"],control.KEYS["x"]])))
    Check("its keys aren't seen",(link.Command("IN","FEFF"),link.Command("IN","DFFF"),link.Command("IN","BFFF"),link.Command("IN","FA")),("FF","FF","FF","00"))
    link.Command("KEYS","0");link.Command("RESUME")
    Open("Skip");Press("return","esc")                                          # (So that it waits at the first screen)
    for item,cold in (("Reset",False),("Reset, clearing",True)):
        control.WriteMemory(link,0x1234,bytes([0x5A]),"PAGEWRITE 2D")
        Open(item)
        Press("return")
        Check(item + " closes it",Menu(),None)
        control.WaitScreen(link,"RETURN key",15)                                # (And RETURN hasn't gone past it.)
        Check(item + ", memory",control.ReadMemory(link,0x1234,1,"PAGEREAD 2D")[0],0 if cold else 0x5A)
        Check(item + ", warm bit",int(link.Command("IN","FB"),16) >> 7,0 if cold else 1)
    Open("Skip");Press("return","esc")

def Speeds():
    def Measure():                                                              # T-states a frame, and frames a second
        a = control.Stats(link);time.sleep(0.6);b = control.Stats(link)
        return (b[1] - a[1]) / (b[3] - a[3]),(b[3] - a[3]) * 1e6 / (b[0] - a[0])
    link.Command("RESET","1");link.Command("RESUME");control.WaitScreen(link,"RETURN key",15)
    for key,name,cycles,flat in (("right","7.16MHz",119318,False),("return","Turbo",59659,True),("right","Normal",59659,False),
                                 ("left","Turbo",59659,True),("left","7.16MHz",119318,False),("left","Normal",59659,False)):
        Open("Speed");Press(key)
        Check("speed",Value("Speed"),name)
        Press("esc")
        c,f = Measure()
        Check(name + ", T-states a frame",abs(c - cycles) < cycles * 0.01,True)
        Check(name + ", frames a second",(f > 100) if flat else abs(f - 59.94) < 2.5,True)

def Inputs():
    link.Command("RESET","1");link.Command("RESUME");control.WaitScreen(link,"RETURN key",15)
    def Hand():                                                                 # With cursor up held
        link.Command("KEYS","0",control.Hex(bytes([control.KEYS["up"]])))
        time.sleep(0.05)
        link.Command("PAUSE");link.Command("OUT","F7","E");value = link.Command("IN","F6")
        link.Command("KEYS","0");link.Command("RESUME");time.sleep(0.05)
        return value
    Check("not a hand controller",Hand(),"FF")
    for name,wanted in (("On","FB"),("Off","FF")):
        Open("Hand");Press("return")
        Check("hand controller",Value("Hand control by keys"),name)
        Press("esc")
        Check("hand controller " + name,Hand(),wanted)
    def Moved():                                                                # How far 80 moves the mouse
        def X(dx):
            link.Command("REPORT","M","0",control.Hex(bytes([dx & 255,dx >> 8 & 255] + [0] * 7)))
            reply = bytes.fromhex(link.Command("ESP32","0C"))
            return reply[1] | reply[2] << 8
        X(-9999)
        return X(80)
    Check("mouse",Moved(),20)
    for key,n in [("right",n) for n in (3,2,1,8)] + [("left",n) for n in (1,2,3,4)]:
        Open("Mouse");Press(key)
        Check("mouse speed",Value("Mouse speed"),"1/{0}".format(n))
        Press("esc")
        Check("mouse at 1/{0}".format(n),Moved(),80 // n)

def Skips():
    where = 0x23D2
    control.WaitScreen(link,"BASIC",15)                                         # (Either screen has that.)
    code = control.ReadMemory(link,where,6,"PAGEREAD 3C")
    Check("the code it changes",code.hex(),"cafd00c38900")
    def Start(item):                                                            # Which screen is it, and is the ROM as it was ?
        link.Command("POKE","3000","20" * 1000)                                 # A warm reset leaves what was there.
        Open(item);Press("return")
        seen = ""
        for i in range(100):
            text = "\n".join(control.ScreenText(link))
            if "RETURN key" in text:
                seen = "first"
                break
            if "plusBASIC" in text and "Ok" in text:
                seen = "BASIC"
                break
            time.sleep(0.05)
        time.sleep(0.2)
        return seen,control.ReadMemory(link,where,6,"PAGEREAD 3C").hex()
    for on,key,wanted in ((True,None,"BASIC"),(False,"return","first"),(True,"right","BASIC")):
        Open("Skip")
        if key:
            Press(key)
        Check("skip",Value("Skip first screen"),"On" if on else "Off")
        Press("esc")
        for item in ("Reset","Reset, clearing","Reset"):
            Check("{0}, {1}".format(item,on),Start(item),(wanted,code.hex()))
    control.Type(link,"PRINT 12*12\\n",10)
    control.WaitScreen(link," 144",5)

def Timing():
    link.Command("RESET","1");link.Command("RESUME");control.WaitScreen(link,"RETURN key",15)
    def Edges():                                                                # Where the border starts and ends, on line 60
        row = control.Picture(link)[60]
        lit = [x for x in range(1280) if row[x * 3 : x * 3 + 3] != b"\0\0\0"]
        return lit[0],lit[-1]
    Check("640",Edges(),(160,1119))
    for key,name,edges in (("return","704 x 480",(112,1167)),("left","640 x 480",(160,1119)),("right","704 x 480",(112,1167)),("return","640 x 480",(160,1119))):
        Open("Video");Press(key)
        Check("timing",Value("Video"),name)
        Check("behind the menu, " + name,Edges(),edges)
        Press("esc");time.sleep(0.1)
        Check(name,Edges(),edges)

def Screenshot():
    storage = control.Storage(link)
    def Take():                                                                 # Save it. The file's name
        Open("Save");Press("return")
        said = [t.strip() for t in Menu()[1] if "Saved as " in t or "no text" in t]
        Press("esc")
        return said[0].split()[-1] if said and "Saved" in said[0] else None
    def Start():
        link.Command("RESET","1","1");link.Command("RESUME");control.WaitScreen(link,"Ok",15)
    Start()
    control.Type(link,'SCREEN 1:CLS:COLOR 1,6:PRINT "HELLO"\\n',10);control.WaitScreen(link,"HELLO",5)
    link.Command("PAUSE")
    before = bytes.fromhex(link.Command("PEEK","3000","800"));screen = control.ScreenText(link)
    link.Command("OUT","EA","5")
    names = [Take(),Take()]
    Check("two names",len(set(names)) == 2 and None not in names,True)
    Check("the palette port is as it was",link.Command("IN","EA"),"05")
    data = storage.ReadAll("/" + names[0])
    Check("the palette's first two",data[2048:2052].hex(),"1101110f")
    Check("40 columns",(len(data),data[:2048] == before,data[-1]),(2081,True,int(link.Command("IN","E0"),16) & 0x61))
    link.Command("RESUME")
    control.Type(link,'CLS\\n',10);control.WaitScreen(link,None,5)
    control.Type(link,'LOAD SCREEN "/{0}"\\n'.format(names[0]),10);control.WaitScreen(link,"HELLO",5)
    for n in names:
        storage.Delete("/" + n)
    Start()
    control.Type(link,'SCREEN 3:PRINT "EIGHTY"\\n',10);control.WaitScreen(link,"EIGHTY",5)
    link.Command("PAUSE")
    name = Take()
    data = storage.ReadAll("/" + name);storage.Delete("/" + name)
    text = "".join(control.ScreenText(link))
    Check("80 columns",(len(data),"EIGHTY" in data[:2048].decode("latin-1"),data[-1] & 0x41),(4129,True,0x41))
    link.Command("OUT","E0","0")
    Check("no text",Take(),None)
    link.Command("RESET","1")

def Network():                                                                  # On and off, and (the board) the cable
    isBoard = "-r" not in sys.argv
    def State():
        return link.Command("NETWORK").split(" ",1)
    def WaitFor(state,seconds):
        end = time.time() + seconds
        while State()[0] != state and time.time() < end:
            time.sleep(0.05)
        return State()[0]
    def Connect():                                                              # What opening a page says. (No one is there)
        link.Command("PAUSE")
        return bytes.fromhex(link.Command("ESP32","1000" + b"tcp://nowhere.invalid:80\0".hex()))[0]
    Check("ready",WaitFor("4",15),"4")
    Open("Network")
    address = State()[1]
    Check("its address",Value("Network"),address)
    Press("right")
    Check("off",(State()[0],Value("Network")),("0","Off"))
    Check("nothing opens",Connect(),0xFA)
    if isBoard:
        time.sleep(1)
    Press("return")
    Check("on again",WaitFor("4",15),"4")
    Check("it is redrawn",Value("Network"),address)
    Check("not found",Connect(),0xFF)
    if isBoard:
        link.Command("NETWORK","0")
        Check("the cable is out",(WaitFor("2",8),Value("Network")),("2","No cable"))
        link.Command("NETWORK","1")
        Check("and in",(WaitFor("4",20),Value("Network")),("4",address))
        first = Value("Time zone")
        hours = []
        for key in ("right","left"):                                            # The next is an hour on
            hours.append(int(bytes.fromhex(link.Command("ESP32","0300"))[9:11]))
            Open("Time zone");Press(key)
        Check("the time zone",(Value("Time zone"),(int(bytes.fromhex(link.Command("ESP32","0300"))[9:11]),(hours[1] - hours[0]) % 24)),(first,(hours[0],1)))
    Press("esc")

SETTINGS = "/aquarius.cfg"
CHANGED = [("Speed","7.16MHz"),("Video","704 x 480"),("Skip first screen","Off"),("Hand control by keys","On"),("Mouse speed","1/3"),("Network","Off")]
DEFAULTS = [("Speed","Normal"),("Video","640 x 480"),("Skip first screen","On"),("Hand control by keys","Off"),("Mouse speed","1/4"),("Network",None)]

def Set(wanted):
    for item,value in wanted:
        Open(item)
        for i in range(9):
            if Value(item) == value or (value is None and Value(item) != "Off"):    # (None : it is on)
                break
            Press("right")
        Check("set " + item,Value(item) == value or (value is None and Value(item) != "Off"),True)
    Press("esc")

def Save():                                                                     # Change all of them. (Then start it again)
    Set(CHANGED)
    Check("the file",control.Storage(link).ReadAll(SETTINGS),b"speed 1\nwide 1\nskip 0\nhandkeys 1\nmouse 3\nnetwork 0\nzone 1\n")

def Kept():                                                                     # and see if they are still so.
    Open("Speed")
    Check("kept",[(i,Value(i)) for i,v in CHANGED],CHANGED)
    Set(DEFAULTS)
    Check("the file",control.Storage(link).ReadAll(SETTINGS),b"speed 0\nwide 0\nskip 1\nhandkeys 0\nmouse 4\nnetwork 1\nzone 1\n")

CARTS = "/carttest"

def Cartridges():                                                               # Ones made here : what is on pages 16-19
    storage = control.Storage(link)
    def Rom(size):                                                              # Each 256 bytes has its own number in it
        return b"".join(bytes([i,255 - i]) * 128 for i in range(size // 256))
    files = { "a8k.rom":Rom(8192),"b16k.ROM":Rom(16384),"c64k.bin":Rom(65536),"d65k.rom":Rom(65536) + b"X","e.txt":b"no" }
    storage.MakeDirectory(CARTS)
    try:
        for name in files:
            storage.WriteAll(CARTS + "/" + name,files[name])
        def Go(name):                                                           # To a file in the list
            for i in range(300):
                row,text = Menu()
                if text[row].strip() == name:
                    return
                Press("down")
            raise control.ControlError("The list has no " + name)
        def Choose(name):
            Open("Cartridge");Press("return")
            if Menu()[1][1] != CARTS:
                Go(CARTS[1:] + "/");Press("return")
            shown = [t.strip() for t in Menu()[1][2:16] if t.strip()]
            Go(name);Press("return")
            return shown
        def Pages():
            link.Command("PAUSE")
            return b"".join(control.ReadMemory(link,a,4096,"PAGEREAD {0:X}".format(16 + p)) for p in range(4) for a in range(0,16384,4096))
        for name in ("a8k.rom","b16k.ROM","c64k.bin"):
            shown = Choose(name)
            Check("the list",shown,["(none)","../","a8k.rom","b16k.ROM","c64k.bin","d65k.rom"])
            Check(name + " closes the menu",Menu(),None)
            Check(name + " is at the end",Pages(),b"\xFF" * (65536 - len(files[name])) + files[name])
            link.Command("RESUME");Open("Cartridge")
            Check(name + " is shown",Value("Cartridge"),name)
            Press("esc")
        Choose("d65k.rom")
        Check("too big",any("64K at most" in t for t in Menu()[1]),True)
        Press("esc");Check("back to the menu",Menu()[1][0].strip(),"Aquarius+");Press("esc")
        Choose("(none)")
        Check("none",Pages(),b"\xFF" * 65536)
        link.Command("RESUME");control.WaitScreen(link,"BASIC",15)
    finally:
        for name in files:
            if storage.Exists(CARTS + "/" + name):
                storage.Delete(CARTS + "/" + name)
        storage.Delete(CARTS)

PARTS = { "resets":Resets,"speeds":Speeds,"inputs":Inputs,"skips":Skips,"timing":Timing,"screenshot":Screenshot,"cartridges":Cartridges,"network":Network }
RESTARTS = { "save":Save,"kept":Kept }                                          # These only if asked for

def Main():
    global link
    args = sys.argv[1:]
    link = control.Link(control.RUNTIME_PORT if "-r" in args else control.DEFAULT_PORT,False)
    try:
        for part in [a for a in args if a != "-r"] or PARTS:
            (PARTS.get(part) or RESTARTS[part])()
        link.Command("KEYS","0");link.Command("RESET","1");link.Command("RESUME")
    finally:
        link.Close()
    print("Menu : {0} passed, {1} failed".format(passed,failed))
    return 1 if failed or not passed else 0

if __name__ == "__main__":
    sys.exit(Main())
