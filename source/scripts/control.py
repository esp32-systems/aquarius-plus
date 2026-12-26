#!/usr/bin/env python3
# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      control.py
#       Purpose :   Control the Aquarius+ emulator (on the board, or the PC) from the PC.
#       Date :      23rd December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
# *******************************************************************************************
#
#       It talks to the control part (components/control) over the board's USB-C port, or the
#       runtime's TCP port (make run ARGS=-control). The board's log is off while it does.
#
#       Files on the storage (SD card) can be listed, copied, renamed and deleted. The machine
#       can be reset, stopped and run for a number of frames, its registers, memory and ports
#       read and changed, programs loaded, and the display saved.
#
#       Run with no arguments, or -h, for the commands. Needs pyserial for the board.
#
# *******************************************************************************************
# *******************************************************************************************

import argparse,os,re,socket,struct,sys,time,zlib

DEFAULT_PORT = "COM3" if os.name == "nt" else "/dev/ttyACM0"
RUNTIME_PORT = "tcp:localhost:6565"
CHUNK = 4096                                                                    # Bytes a command carries

class ControlError(Exception):
    pass

# *******************************************************************************************
#
#                               The link to the board or runtime
#
# *******************************************************************************************

class Link:
    def __init__(self,port,verbose = False):
        self.verbose = verbose
        self.buffer = b""
        if port.startswith("tcp:"):
            host,number = port[4:].rsplit(":",1)
            try:
                self.socket = socket.create_connection((host,int(number)),timeout = 5)
            except OSError as e:
                raise ControlError("Can't connect to {0} : is the runtime running with -control ? ({1})".format(port,e))
            self.socket.setsockopt(socket.IPPROTO_TCP,socket.TCP_NODELAY,1)
            self.serial = None
        else:
            try:
                import serial
            except ImportError:
                raise ControlError("pyserial is needed for the board : pip install pyserial")
            try:
                self.serial = serial.Serial(port,115200,timeout = 0.1)
            except serial.SerialException as e:
                raise ControlError("Can't open {0} ({1})".format(port,e))
            self.socket = None
        self._Start()

    def _Send(self,data):
        if self.socket is not None:
            self.socket.sendall(data)
        else:
            self.serial.write(data)

    def _Receive(self):
        if self.socket is not None:
            self.socket.settimeout(0.1)
            try:
                data = self.socket.recv(65536)
                if data == b"":
                    raise ControlError("The connection was closed")
                return data
            except socket.timeout:
                return b""
        return self.serial.read(max(1,self.serial.in_waiting))

    def _ReadLine(self,timeout):
        end = time.time() + timeout
        while b"\n" not in self.buffer:
            if time.time() > end:
                raise ControlError("No reply")
            self.buffer += self._Receive()
        line,self.buffer = self.buffer.split(b"\n",1)
        return line.decode("latin-1").strip()

    #
    #       Start : HELLO, until it is answered, skipping any log text before it.
    #
    def _Start(self):
        for attempt in range(5):
            self._Send(b"\nHELLO\n")
            end = time.time() + 2
            while time.time() < end:
                try:
                    line = self._ReadLine(end - time.time())
                except ControlError:
                    break
                if line.startswith("OK AQPLUSCONTROL"):
                    time.sleep(0.05)                                            # Anything after it : discard.
                    self.buffer = b""
                    self._Receive()
                    return
        raise ControlError("The Aquarius+ does not answer : is the emulator running ?")

    #
    #       Send a command, return the reply after OK (or raise its error).
    #
    def Command(self,*words,timeout = 10):
        text = " ".join(str(w) for w in words)
        if self.verbose:
            print(">",text[:100],file = sys.stderr)
        self._Send(text.encode("latin-1") + b"\n")
        reply = self._ReadLine(timeout)
        if self.verbose:
            print("<",reply[:100],file = sys.stderr)
        if reply.startswith("ERR"):
            raise ControlError("{0} : {1}".format(words[0],reply[4:]))
        if not reply.startswith("OK"):
            raise ControlError("{0} : strange reply {1}".format(words[0],reply[:40]))
        return reply[3:]

    def Close(self):
        try:
            self.Command("BYE",timeout = 2)
        except Exception:
            pass
        if self.socket is not None:
            self.socket.close()
        else:
            self.serial.close()

def Hex(data):
    return data.hex().upper() if len(data) > 0 else ""

def Name(name):
    return Hex(name.encode("latin-1"))

# *******************************************************************************************
#
#                                   Files on the storage
#
# *******************************************************************************************

class Storage:
    def __init__(self,link):
        self.link = link

    def List(self,directory = "/"):
        reply = self.link.Command("DIR",Name(directory) or "2F")
        entries = []
        for item in reply.split(",") if reply != "" else []:
            kind,size,name = item.split(":",2)
            name = bytes.fromhex(name).decode("latin-1")
            if name not in (".",".."):
                entries.append((name,kind == "D",int(size,16)))
        return sorted(entries,key = lambda e: (not e[1],e[0].lower()))

    def Read(self,name,offset,count):
        return bytes.fromhex(self.link.Command("READ",Name(name),"{0:X}".format(offset),"{0:X}".format(count)))

    def ReadAll(self,name,progress = None):
        data = b""
        while True:
            part = self.Read(name,len(data),CHUNK)
            data += part
            if progress:
                progress(len(data))
            if len(part) < CHUNK:
                return data

    def Write(self,name,offset,data):
        self.link.Command("WRITE",Name(name),"{0:X}".format(offset),Hex(data))

    def WriteAll(self,name,data,progress = None):
        self.link.Command("CREATE",Name(name))
        for offset in range(0,len(data),CHUNK):
            self.Write(name,offset,data[offset:offset+CHUNK])
            if progress:
                progress(offset + len(data[offset:offset+CHUNK]))

    def Delete(self,name):
        self.link.Command("DELETE",Name(name))

    def Rename(self,old,new):
        self.link.Command("RENAME",Name(old),Name(new))

    def MakeDirectory(self,name):
        self.link.Command("MKDIR",Name(name))

    def Exists(self,name):
        directory,_,leaf = name.rstrip("/").rpartition("/")
        return any(e[0] == leaf for e in self.List(directory or "/"))

# *******************************************************************************************
#
#                                       The machine
#
# *******************************************************************************************

FRAME_RATE = 60000 / 1001                                                       # 59.94 frames a second
FRAME_CYCLES = 59718.75                                                         # T-states each, at normal speed

REGISTERS = ["AF","BC","DE","HL","IX","IY","SP","PC","AF'","BC'","DE'","HL'","I","R","IM","IFF"]

#
#       A hand controller's bits, which go to 0. Two directions together are a diagonal, which
#       has bit 4 as well.
#
CONTROLLER = { "down":0x01,"right":0x02,"up":0x04,"left":0x08,
               "k1":0x40,"k2":0x84,"k3":0xA0,"k4":0x20,"k5":0x82,"k6":0x81 }

PORT_NAMES = ["VCTRL","VSCRX_L","VSCRX_H","VSCRY","VSPRSEL","VSPRX_L","VSPRX_H","VSPRY","VSPRIDX","VSPRATTR",
              "VPALSEL","VPALDATA","VLINE","VIRQLINE","IRQMASK","IRQSTAT","BANK0","BANK1","BANK2","BANK3",
              "ESPCTRL","ESPDATA","PSG1DATA","PSG1ADDR","PSG2DATA","PSG2ADDR","KEYBUF","SYSCTRL","CASSETTE",
              "VSYNC","PRINTER","KEYBOARD"]

def ControllerByte(text):
    value,directions = 0xFF,0
    for name in text.lower().split("+"):
        if name in ("none",""):
            continue
        if name not in CONTROLLER:
            raise ControlError("No button {0} : {1}".format(name," ".join(CONTROLLER)))
        value &= ~CONTROLLER[name]
        if CONTROLLER[name] < 0x10:
            directions += 1
    return value & (0xEF if directions == 2 else 0xFF)

#
#       Keys, by name, as their USB codes. SHIFT, CTRL, ALT and WIN are bits of a byte.
#
KEYS = { "return":0x28,"enter":0x28,"esc":0x29,"backspace":0x2A,"tab":0x2B,"space":0x2C,"-":0x2D,"=":0x2E,
         "[":0x2F,"]":0x30,"\\":0x31,";":0x33,"'":0x34,"`":0x35,",":0x36,".":0x37,"/":0x38,"caps":0x39,
         "print":0x46,"scroll":0x47,"pause":0x48,"insert":0x49,"home":0x4A,"pageup":0x4B,"delete":0x4C,
         "end":0x4D,"pagedown":0x4E,"right":0x4F,"left":0x50,"down":0x51,"up":0x52,"0":0x27 }
KEYS.update({ chr(97 + i):4 + i for i in range(26) })
KEYS.update({ chr(49 + i):0x1E + i for i in range(9) })
KEYS.update({ "f{0}".format(i + 1):0x3A + i for i in range(12) })
MODIFIERS = { "ctrl":0x01,"shift":0x02,"alt":0x04,"win":0x08,"rctrl":0x10,"rshift":0x20,"altgr":0x40 }

def PressKeys(link,text,seconds):                                               # Joined with +
    modifiers,codes = 0,[]
    for name in text.lower().split("+"):
        if name in MODIFIERS:
            modifiers |= MODIFIERS[name]
        elif name in KEYS:
            codes.append(KEYS[name])
        else:
            raise ControlError("No key {0} : {1}".format(name," ".join(list(MODIFIERS) + list(KEYS))))
    link.Command("KEYS","{0:X}".format(modifiers),*([Hex(bytes(codes))] if codes else []))
    time.sleep(seconds)
    link.Command("KEYS","0")

#
#       Typing : text, with \\n for RETURN and {name} for the keys here, as the buffer has them.
#
TYPED = { "return":0x0D,"esc":0x03,"backspace":0x08,"tab":0x09,"delete":0x7F,"insert":0x9D,"home":0x9B,"end":0x9A,
          "pageup":0x8A,"pagedown":0x8B,"up":0x8F,"down":0x9F,"left":0x9E,"right":0x8E }
TYPED.update({ "f{0}".format(i + 1):(0x80 if i < 8 else 0x88) + i for i in range(12) })
TYPED.update({ "ctrl-" + chr(97 + i):i + 1 for i in range(26) })

def TypeBytes(text):
    out = bytearray()
    for part in re.split(r"(\{[a-z0-9-]+\})",text.replace("\\n","\r").replace("\n","\r")):
        if part.startswith("{") and part.endswith("}") and part[1:-1] in TYPED:
            out.append(TYPED[part[1:-1]])
        else:
            out += part.encode("latin-1","replace")
    return bytes(out)

def Type(link,text,timeout):
    data = TypeBytes(text)
    for start in range(0,len(data),1000):
        link.Command("TYPE",Hex(data[start:start+1000]))
        end = time.time() + timeout
        while int(link.Command("TYPE"),16) != 0:
            if time.time() > end:
                raise ControlError("Nothing is taking what is typed")
            time.sleep(0.03)

def ScreenText(link):
    columns,rows,data = link.Command("SCREEN").split()
    columns,data = int(columns,16),bytes.fromhex(data)
    return ["".join(chr(c) if 32 <= c < 127 else "." for c in data[i:i+columns]).rstrip() for i in range(0,len(data),columns)]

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

def WaitFrames(link,timeout):                                                   # Until RUN's frames are done
    end = time.time() + timeout
    while int(link.Command("STATUS").split()[1],16) != 0:
        if time.time() > end:
            raise ControlError("The frames took too long")
        time.sleep(0.02)

#
#       Memory : as the Z80 sees it, or (page not None) a page of 16K.
#
def ReadMemory(link,page,address,count):
    data = b""
    while len(data) < count:
        n = min(CHUNK,count - len(data))
        where = "{0:X}".format(address + len(data))
        if page is None:
            data += bytes.fromhex(link.Command("PEEK",where,"{0:X}".format(n)))
        else:
            data += bytes.fromhex(link.Command("PAGEREAD","{0:X}".format(page),where,"{0:X}".format(n)))
    return data

def WriteMemory(link,page,address,data):
    for offset in range(0,len(data),CHUNK):
        where = "{0:X}".format(address + offset)
        if page is None:
            link.Command("POKE",where,Hex(data[offset:offset+CHUNK]))
        else:
            link.Command("PAGEWRITE","{0:X}".format(page),where,Hex(data[offset:offset+CHUNK]))

def Dump(address,data):
    for i in range(0,len(data),16):
        row = data[i:i+16]
        text = "".join(chr(b) if 0x20 <= b < 0x7F else "." for b in row)
        print("{0:04X}  {1:<48} {2}".format(address + i," ".join("{0:02X}".format(b) for b in row),text))

#
#       The display, as rows of red, green and blue bytes, and saved as a PNG.
#
def Picture(link):
    rows = []
    for y in range(720):
        reply = link.Command("LINE","{0:X}".format(y))
        if reply == "=":
            rows.append(rows[-1])
        else:
            rows.append(b"".join(bytes.fromhex(reply[i+3:i+9]) * int(reply[i:i+3],16) for i in range(0,len(reply),9)))
    return rows

def SavePNG(name,rows):
    def Chunk(kind,data):
        return struct.pack(">I",len(data)) + kind + data + struct.pack(">I",zlib.crc32(kind + data))
    with open(name,"wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n" + Chunk(b"IHDR",struct.pack(">IIBBBBB",len(rows[0]) // 3,len(rows),8,2,0,0,0)))
        f.write(Chunk(b"IDAT",zlib.compress(b"".join(b"\0" + r for r in rows))) + Chunk(b"IEND",b""))

# *******************************************************************************************
#
#                               How fast it goes, and what takes the time
#
# *******************************************************************************************

def Stats(link):                                                                # us, T-states, us busy, frames, drawn, memory
    return [int(v,16) for v in link.Command("STATS").split()]

def Tasks(link):                                                                # name : (core, us since the last time)
    reply = link.Command("TASKS")
    tasks = {}
    for item in reply.split(",") if reply != "" else []:
        name,core,us = item.split(":")
        tasks[name] = (int(core),int(us,16))
    return tasks

def Measure(link,seconds,speed,cores):
    old = int(link.Command("SPEED"),16)
    paused = link.Command("STATUS").split()[0] == "1"
    link.Command("RESUME")
    link.Command("SPEED","{0:X}".format(speed))
    try:
        time.sleep(1)                                                           # (Settle.)
        a = Stats(link);Tasks(link);link.Command("LINETIMES")
        time.sleep(seconds)
        b = Stats(link);tasks = Tasks(link)
        lines = [int(n,16) for n in link.Command("LINETIMES").split()]
    finally:
        link.Command("SPEED","{0:X}".format(old))
        if paused:
            link.Command("PAUSE")
    us,cycles,busy,frames,drawn = [b[i] - a[i] for i in range(5)]
    print("{0} for {1:.1f} seconds".format("Flat out" if speed == 0 else "{0} times real speed".format(speed),us / 1e6))
    print("  Frames          : {0:.1f} a second ({1:.2f} times real speed), {2:.1f} of them drawn".format(
        frames * 1e6 / us,frames * 1e6 / us / FRAME_RATE,drawn * 1e6 / us))
    print("  Z80             : {0:.2f}MHz".format(cycles / us))
    print("  The machine     : {0:.1f}% of core 0, and of the rest, control, USB and waiting".format(busy * 100 / us))
    if lines[1] and lines[3]:
        print("  Drawing a line  : {0:.1f}us, {1:.1f}us of it to make it, the slowest {2:.1f}us (it is shown for 63.6us)".format(
            lines[0] / lines[1] / lines[3],lines[4] / lines[1] / lines[3],lines[2] / lines[3]))
    print("  Memory free     : {0}K on the chip".format(b[5] // 1024))
    if cores:
        if not tasks:
            print("(The PC has no tasks.)")
        for core in (0,1,-1):
            names = sorted((n for n in tasks if tasks[n][0] == core and tasks[n][1] * 1000 > us),key = lambda n: -tasks[n][1])
            if core == 0 and tasks:
                print("  Core 0          : main has all but what is shown")
            for n in names:
                if n != "main":
                    print("  {0:<15} : {1:<14} {2:5.1f}%".format("Core {0}".format(core) if core >= 0 else "Either core",
                          "idle" if n.startswith("IDLE") else n,tasks[n][1] * 100 / us))

# *******************************************************************************************
#
#                                           Commands
#
# *******************************************************************************************

def Progress(name,total):
    if total < CHUNK * 4 or not sys.stderr.isatty():
        return None
    def show(done):
        print("\r{0} : {1}%".format(name,done * 100 // max(1,total)),end = "",file = sys.stderr)
        if done >= total:
            print(file = sys.stderr)
    return show

def Number(text):
    try:
        return ReadNumber(text.strip().lower())
    except ValueError:
        raise ControlError("Not a number : {0}".format(text)) from None

def ReadNumber(text):
    if text.startswith("$"):
        return int(text[1:],16)
    if text.startswith("0x"):
        return int(text[2:],16)
    if text.startswith("#"):
        return int(text[1:])
    return int(text,16)

def Main():
    parser = argparse.ArgumentParser(description = "Control the Aquarius+ emulator, on the board or on the PC.",
        formatter_class = argparse.RawDescriptionHelpFormatter,
        epilog = """commands:
  ls [dir]                      list the storage (SD card)
  get <file> [local]            copy a file from the storage
  put <local> ... [file|dir/]   copy a file to the storage, or several into a directory
  rm <file> ...                 delete files, or empty directories
  mv <old> <new>                rename a file
  mkdir <dir>                   make a directory
  roms [local dir]              put the ROMs in /roms/aquarius (from build/roms/aquarius)

  reset [cold]                  reset, as the reset key, or as turning it off and on
  pause / resume                stop and start it
  run <frames>                  run that many frames (59.94 a second), then pause
  speed [n]                     show or set the speed : 1-16 times, 0 flat out
  status                        paused or not, and the frame count
  tape [file | -]               what tape is in, or put in a .caq (- takes it out)
  cartridge [file]              put in a cartridge from the storage, or take it out, and start again
  network                       its state, and its address

  regs [reg=value ...]          show the Z80's registers, or change them
                                (AF BC DE HL IX IY SP PC A F B C D E H L I R)
  peek <address> [count]        show memory, as the Z80 sees it (-p : in a page)
  poke <address> <byte> ...     change memory (-p : in a page)
  ports                         the ports $E0-$FF, not changed by reading them
  out <port> <byte>             write a port
  joy <1|2> <buttons>           hold a hand controller's buttons, joined with + : up down
                                left right k1 k2 k3 k4 k5 k6, or none to let go
  key <keys> ...                press keys, one after another. Those joined with + go
                                together (ctrl+shift+a) ; scroll is the debugger's
  type <text>                   type text, as the machine takes it : \\n or {return}, {esc}
                                {backspace} {tab} {delete} {insert} {home} {end} {up} {down}
                                {left} {right} {pageup} {pagedown} {f1}-{f12} {ctrl-a}-{ctrl-z}
                                are keys. -w waits until the screen stops changing.
  screen                        show the text screen
  load <local> [address] [go]   put a file from the PC in memory (-p : in a page ; default
                                address 0), and start it there

  test <local>                  run a test program (source/tests/machine) from page 32, show
                                what it prints, and go back to the ROMs. The exit code is its.
  shot [local]                  save the display, as a PNG file (default shot.png)
  bench [seconds]               run flat out for a time (default 10) : its speed
  cores [seconds] [speed]       what each core is doing (default : 10 seconds, real speed)

numbers are hex ($ or 0x may go before them, # for decimal).""")
    parser.add_argument("--port",help = "the board's port (default {0}), or tcp:host:port".format(DEFAULT_PORT))
    parser.add_argument("-r","--runtime",action = "store_true",help = "the PC version, at " + RUNTIME_PORT)
    parser.add_argument("-p","--page",help = "peek, poke and load : the page (0-3F), whatever the banks are")
    parser.add_argument("-w","--wait",action = "store_true",help = "type : wait for the screen to stop changing")
    parser.add_argument("-t","--timeout",type = float,default = 60,help = "seconds to wait for run")
    parser.add_argument("-v","--verbose",action = "store_true",help = "show the commands sent")
    parser.add_argument("command",nargs = argparse.REMAINDER)
    args = parser.parse_args()
    if not args.command:
        parser.print_help()
        return 0
    link = Link(args.port or (RUNTIME_PORT if args.runtime else DEFAULT_PORT),args.verbose)
    try:
        Run(link,args.command,args)
    finally:
        link.Close()
    return 0

def Need(words,low,high,usage):
    if not low <= len(words) <= high:
        raise ControlError("usage : " + usage)

def Run(link,words,args):
    command,words = words[0].lower(),words[1:]
    storage = Storage(link)
    page = Number(args.page) if args.page is not None else None
    if command == "ls":
        Need(words,0,1,"ls [dir]")
        for name,isDirectory,size in storage.List(words[0] if words else "/"):
            print("{0:>10}  {1}".format("<dir>" if isDirectory else size,name))
    elif command == "get":
        Need(words,1,2,"get <file> [local]")
        data = storage.ReadAll(words[0])
        local = words[1] if len(words) > 1 else os.path.basename(words[0])
        open(local,"wb").write(data)
        print("{0} : {1} bytes".format(local,len(data)))
    elif command == "put":
        Need(words,1,999,"put <local> ... [file|dir/]")
        target = words.pop() if len(words) > 1 else ""
        if len(words) > 1 and not target.endswith("/"):
            raise ControlError("Several files go into a directory : end its name with /")
        for local in words:
            name = target + os.path.basename(local) if target == "" or target.endswith("/") else target
            data = open(local,"rb").read()
            storage.WriteAll(name,data,Progress(name,len(data)))
            print("{0} : {1} bytes".format(name,len(data)))
    elif command == "rm":
        Need(words,1,999,"rm <file> ...")
        for name in words:
            storage.Delete(name)
    elif command == "mv":
        Need(words,2,2,"mv <old> <new>")
        storage.Rename(words[0],words[1])
    elif command == "roms":
        Need(words,0,1,"roms [local dir]")
        source = words[0] if words else os.path.join(os.path.dirname(os.path.abspath(__file__)),"../../build/roms/aquarius")
        if not os.path.isdir(source) or not os.listdir(source): raise ControlError("There are none in {0} : see documents/roms.md".format(source))
        for name in ("/roms","/roms/aquarius"):
            if (name.split("/")[-1],True) not in [ (n,d) for n,d,_ in storage.List(name.rsplit("/",1)[0] or "/") ]: storage.MakeDirectory(name)
        for name in sorted(os.listdir(source)):
            data = open(os.path.join(source,name),"rb").read()
            storage.WriteAll("/roms/aquarius/" + name,data,Progress(name,len(data)))
            print("/roms/aquarius/{0} : {1} bytes".format(name,len(data)))
    elif command == "mkdir":
        Need(words,1,1,"mkdir <dir>")
        storage.MakeDirectory(words[0])
    elif command == "reset":
        Need(words,0,1,"reset [cold]")
        link.Command("RESET","1" if words else "0","1")
    elif command == "pause":
        link.Command("PAUSE")
    elif command == "resume":
        link.Command("RESUME")
    elif command == "run":
        Need(words,1,1,"run <frames> (decimal)")
        link.Command("RUN","{0:X}".format(int(words[0])))
        WaitFrames(link,args.timeout)
    elif command == "speed":
        Need(words,0,1,"speed [n]")
        n = int(link.Command("SPEED",*["{0:X}".format(int(w)) for w in words]),16)
        print("Flat out" if n == 0 else "{0} times real speed".format(n))
    elif command == "tape":
        Need(words,0,1,"tape [file | -]")
        at,_,name = link.Command("TAPE",*[w if w == "-" else Hex(w.encode("latin-1")) for w in words]).partition(" ")
        print("{0}, at {1}%".format(name,int(at,16)) if name else "None")
    elif command == "cartridge":
        Need(words,0,1,"cartridge [file]")
        link.Command("CARTRIDGE",*[Hex(w.encode("latin-1")) for w in words])
        link.Command("RESET","1","1")
    elif command == "network":
        Need(words,0,0,"network")
        state,address = (link.Command("NETWORK").split(" ",1) + [""])[:2]
        print(address or ("Off","Not working","No cable","No address yet","Ready")[int(state,16)])
    elif command == "status":
        paused,left,frames = link.Command("STATUS").split()
        print("{0}, {1} frames run".format("Paused" if paused == "1" else "Running",int(frames,16)))
    elif command == "regs":
        for setting in words:
            if "=" not in setting:
                raise ControlError("usage : regs [reg=value ...]")
            reg,value = setting.split("=",1)
            link.Command("SETREG",reg.upper(),"{0:X}".format(Number(value)))
        values = link.Command("REGS").split()
        f = int(values[0],16)
        flags = "".join(c if f & (0x80 >> i) else "." for i,c in enumerate("SZYHXPNC"))
        pairs = ["{0}={1}".format(n,v) for n,v in zip(REGISTERS,values)]
        print("  ".join(pairs[:8]) + "  " + flags)
        print("  ".join(pairs[8:]))
    elif command == "peek":
        Need(words,1,2,"peek <address> [count]")
        address = Number(words[0])
        Dump(address,ReadMemory(link,page,address,Number(words[1]) if len(words) > 1 else 0x40))
    elif command == "poke":
        Need(words,2,999,"poke <address> <byte> ...")
        WriteMemory(link,page,Number(words[0]),bytes(Number(w) & 0xFF for w in words[1:]))
    elif command == "ports":
        data = bytes.fromhex(link.Command("PORTS"))
        for row in range(8):
            print("   ".join("{0:02X} {1:<9} {2:02X}".format(0xE0 + i,PORT_NAMES[i],data[i]) for i in range(row,32,8)))
    elif command == "out":
        Need(words,2,2,"out <port> <byte>")
        link.Command("OUT","{0:X}".format(Number(words[0])),"{0:X}".format(Number(words[1])))
    elif command == "joy":
        Need(words,2,2,"joy <1|2> <buttons>")
        link.Command("JOY",int(words[0]) - 1,"{0:X}".format(ControllerByte(words[1])))
    elif command == "key":
        Need(words,1,999,"key <keys> ...")
        for keys in words:
            PressKeys(link,keys,0.08)
            time.sleep(0.04)
    elif command == "type":
        Need(words,1,999,"type <text>")
        Type(link," ".join(words),args.timeout)
        if args.wait:
            WaitScreen(link,None,args.timeout)
    elif command == "screen":
        Need(words,0,0,"screen")
        print("\n".join(ScreenText(link)).rstrip())
    elif command == "load":
        go = len(words) > 1 and words[-1] == "go"
        if go:
            words.pop()
        Need(words,1,2,"load <local> [address] [go]")
        data = open(words[0],"rb").read()
        address = Number(words[1]) if len(words) > 1 else 0
        WriteMemory(link,page,address,data)
        if go:
            link.Command("SETREG","PC","{0:X}".format(address))
        print("${0:04X}-${1:04X}".format(address,address + len(data) - 1))
    elif command == "test":
        Need(words,1,1,"test <local>")
        data = open(words[0],"rb").read()
        data += bytes(-len(data) % 0x4000)                                      # (The rest of its last page is 0.)
        link.Command("PAUSE")
        for n in range(0,len(data),0x4000):
            WriteMemory(link,0x20 + n // 0x4000,0,data[n:n+0x4000])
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
    elif command == "shot":
        Need(words,0,1,"shot [local]")
        local = words[0] if words else "shot.png"
        SavePNG(local,Picture(link))
        print(local)
    elif command == "bench":
        Need(words,0,1,"bench [seconds]")
        Measure(link,float(words[0]) if words else 10,0,False)
    elif command == "cores":
        Need(words,0,2,"cores [seconds] [speed]")
        Measure(link,float(words[0]) if words else 10,int(words[1]) if len(words) > 1 else 1,True)
    else:
        raise ControlError("Unknown command {0} (-h for the commands)".format(command))

if __name__ == "__main__":
    try:
        sys.exit(Main())
    except ControlError as e:
        print("Error :",e,file = sys.stderr)
        sys.exit(1)
    except ValueError as e:                                                     # (A count, speed or player.)
        print("Error : not a number :",e,file = sys.stderr)
        sys.exit(1)
    except (FileNotFoundError,PermissionError) as e:
        print("Error :",e,file = sys.stderr)
        sys.exit(1)
