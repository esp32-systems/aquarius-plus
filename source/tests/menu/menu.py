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
        Press("print")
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
    Press("print")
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
    Press("print");Press("print")
    Check("Print Screen closes it",Menu(),None)
    control.WaitScreen(link,"RETURN key",15)
    link.Command("PAUSE");link.Command("OUT","FA","0");Press("print")
    link.Command("KEYS","0",control.Hex(bytes([control.KEYS["z"],control.KEYS["print"]])))
    Check("its keys aren't seen",(link.Command("IN","FEFF"),link.Command("IN","DFFF"),link.Command("IN","BFFF"),link.Command("IN","FA")),("FF","FF","FF","00"))
    link.Command("KEYS","0");link.Command("RESUME")
    for item,cold in (("Reset",False),("Reset, clearing",True)):
        control.WriteMemory(link,45,0x1234,bytes([0x5A]))
        Open(item)
        Press("return")
        Check(item + " closes it",Menu(),None)
        control.WaitScreen(link,"RETURN key",15)                                # (And RETURN hasn't gone past it.)
        Check(item + ", memory",control.ReadMemory(link,45,0x1234,1)[0],0 if cold else 0x5A)
        Check(item + ", warm bit",int(link.Command("IN","FB"),16) >> 7,0 if cold else 1)

def Speeds():
    def Measure():                                                              # T-states a frame, and frames a second
        a = control.Stats(link);time.sleep(0.6);b = control.Stats(link)
        return (b[1] - a[1]) / (b[3] - a[3]),(b[3] - a[3]) * 1e6 / (b[0] - a[0])
    link.Command("RESET","1");link.Command("RESUME");control.WaitScreen(link,"RETURN key",15)
    for key,name,cycles,flat in (("right","Turbo",119318,False),("return","Flat out",59659,True),("right","Normal",59659,False),
                                 ("left","Flat out",59659,True),("left","Turbo",119318,False),("left","Normal",59659,False)):
        Open("Speed");Press(key)
        Check("speed",Value("Speed"),name)
        Press("esc")
        c,f = Measure()
        Check(name + ", T-states a frame",abs(c - cycles) < cycles * 0.01,True)
        Check(name + ", frames a second",(f > 100) if flat else abs(f - 59.94) < 2.5,True)

PARTS = { "resets":Resets,"speeds":Speeds }

def Main():
    global link
    args = sys.argv[1:]
    link = control.Link(control.RUNTIME_PORT if "-r" in args else control.DEFAULT_PORT,False)
    try:
        for part in [a for a in args if a != "-r"] or PARTS:
            PARTS[part]()
        link.Command("KEYS","0");link.Command("RESET","1");link.Command("RESUME")
    finally:
        link.Close()
    print("Menu : {0} passed, {1} failed".format(passed,failed))
    return 1 if failed or not passed else 0

if __name__ == "__main__":
    sys.exit(Main())
