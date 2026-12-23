#!/usr/bin/env python3
# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      network.py 
#       Purpose :   Tests http:// https:// and tcp:// against servers made here.       
#       Date :      23rd December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
# *******************************************************************************************
#
#
#       network.py [-r] [part ...]
#
#       It is the servers, and asks the ESP32 to talk to them. -r is the PC's emulator, run with
#       -control ; without it, the board, which must be on the same network as this PC. The parts
#       are in PARTS, at the end ; with none given, all of them.
#
import os,socket,sys,threading,time
sys.path.insert(0,os.path.join(os.path.dirname(os.path.abspath(__file__)),"../../scripts"))
import control

link = None
address = "127.0.0.1"                                                           # This PC, as the emulator sees it
failed = passed = 0

OPEN,CLOSE,READ,WRITE,SEEK,TELL,STAT,CLOSEALL,LSEEK,READLINE = 0x10,0x11,0x12,0x13,0x14,0x15,0x1D,0x1F,0x23,0x21
NOTFOUND,TOOMANY,PARAMETER,EOF,OTHER = 255,254,253,252,250

def Check(name,got,wanted):
    global failed,passed
    if got == wanted:
        passed += 1
    else:
        failed += 1
        print("FAIL {0} : {1} not {2}".format(name,got,wanted))

def ESP(*data):
    return bytes.fromhex(link.Command("ESP32",control.Hex(bytes(data)),timeout = 20))

def Open(name,flags = 0):                                                       # A file number, or an error
    return ESP(OPEN,flags,*name.encode(),0)[0]

def Read(n,size):                                                               # Data, or an error
    r = ESP(READ,n,size & 255,size >> 8)
    return r[0] if r[0] else r[3:3 + (r[1] | r[2] << 8)]

def ReadAll(n,size,wait = 5):                                                   # This much, as it comes
    data,end = b"",time.time() + wait
    while len(data) < size and time.time() < end:
        r = Read(n,min(1000,size - len(data)))
        if isinstance(r,int):
            return data,r
        data += r
    return data

def Write(n,data):
    r = ESP(WRITE,n,len(data) & 255,len(data) >> 8,*data)
    return r[0] if r[0] else r[1] | r[2] << 8

def Close(n):
    return ESP(CLOSE,n)[0]

class Server:                                                                   # tcp:// : each connection is given to a function
    def __init__(self,function):
        self.socket = socket.create_server(("",0))
        self.port = self.socket.getsockname()[1]
        self.function = function
        threading.Thread(target = self._Run,daemon = True).start()
    def _Run(self):
        while True:
            try:
                s,_ = self.socket.accept()
            except OSError:
                return
            threading.Thread(target = self.function,args = (s,),daemon = True).start()
    def Name(self):
        return "tcp://{0}:{1}".format(address,self.port)
    def Close(self):
        self.socket.close()

def Late():                                                                     # A slow server doesn't stop the machine.
    full = socket.create_server(("",0),backlog = 0)                             # It never accepts, so once it is full
    port = full.getsockname()[1]                                                # connecting takes for ever.
    fill = []
    for i in range(4):
        s = socket.socket();s.setblocking(False)
        s.connect_ex(("127.0.0.1",port));fill.append(s)
    name = "tcp://{0}:{1}".format(address,port)
    def Ask():
        link.Command("OUT","F4","80")
        for b in bytes([OPEN,0]) + name.encode() + b"\0":
            link.Command("OUT","F5","{0:X}".format(b))
    link.Command("RESET","1");link.Command("RESUME")
    control.WaitScreen(link,"RETURN key",15)
    link.Command("PAUSE");Ask()
    Check("no answer yet",link.Command("IN","F4"),"00")
    a = control.Stats(link);link.Command("RESUME")
    time.sleep(1.5)
    b = control.Stats(link);link.Command("PAUSE")
    Check("it runs at its speed",abs((b[3] - a[3]) * 1e6 / (b[0] - a[0]) - 59.94) < 2,True)
    Check("still no answer",link.Command("IN","F4"),"00")
    start = time.time() - 1.6
    while link.Command("IN","F4") == "00" and time.time() < start + 10:
        time.sleep(0.05)
    Check("it gives up after 5 seconds",(link.Command("IN","F5"),4 < time.time() - start < 7),("{0:02X}".format(OTHER),True))
    def Start():                                                                # How long it takes to start
        start = time.time()
        link.Command("RESET","1");link.Command("RESUME")
        control.WaitScreen(link,"RETURN key",15,0)
        link.Command("PAUSE")
        return time.time() - start
    usual = Start()
    Ask()                                                                       # Reset while it is waiting
    Check("reset doesn't wait for it",Start() < usual + 1,True)
    for s in fill:
        s.close()
    full.close()

def TCP():
    link.Command("PAUSE")
    got,finish = [],threading.Event()
    def Echo(s):                                                                # Sends back what it gets, until Q
        while True:
            d = s.recv(65536)
            if not d:
                got.append("closed")
                return
            s.sendall(d)
            if d.endswith(b"Q"):
                s.close()
                return
    server = Server(Echo)
    n = Open(server.Name())
    Check("opens",n,0)
    Check("nothing yet",Read(n,100),b"")
    Check("read 0",Read(n,0),b"")
    Check("write",Write(n,b"Hello"),5)
    Check("read",ReadAll(n,5),b"Hello")
    Check("nothing more",Read(n,100),b"")
    Write(n,b"0123456789")
    Check("some of it",ReadAll(n,4),b"0123")
    Check("the rest",ReadAll(n,6),b"456789")
    big = bytes(i * 7 + (i >> 8) & 255 for i in range(3000))
    Check("write a lot",[Write(n,big[i:i + 1500]) for i in range(0,3000,1500)],[1500,1500])
    Check("read a lot",ReadAll(n,3000),big)
    for name,r in (("SEEK",ESP(SEEK,n,0,0,0,0)),("TELL",ESP(TELL,n)),("LSEEK",ESP(LSEEK,n,0,0,0,0,0)),("READLINE",ESP(READLINE,n,80,0))):
        Check(name,r[0],OTHER)
    Check("STAT",ESP(STAT,*server.Name().encode(),0)[0],OTHER)
    m = Open(server.Name().replace("tcp","TCP"),1)                              # Another, in capitals, and flags do nothing
    Check("another",m,1)
    Write(m,b"two");Write(n,b"one")
    Check("not mixed up",(ReadAll(n,3),ReadAll(m,3)),(b"one",b"two"))
    Write(n,b"byeQ")
    Check("the last of it",ReadAll(n,4),b"bye" + b"Q")
    end = time.time() + 5
    while Read(n,10) == b"" and time.time() < end:
        pass
    Check("then the end",(Read(n,10),Read(n,10)),(EOF,EOF))
    Check("close",(Close(n),Close(n),Read(n,1)),(0,PARAMETER,PARAMETER))
    Close(m);time.sleep(0.3)
    Check("the server sees it",got,["closed"])
    files = [Open(server.Name()) for i in range(11)]
    Check("ten can be open",files,list(range(10)) + [TOOMANY])
    ESP(CLOSEALL);time.sleep(0.3)
    Check("CLOSEALL",len(got),11)
    server.Close()
    refused = socket.create_server(("",0));port = refused.getsockname()[1];refused.close()
    for name,wanted in (("tcp://{0}:{1}".format(address,port),OTHER),("tcp://{0}".format(address),PARAMETER),("tcp://{0}:".format(address),PARAMETER),
                        ("tcp://{0}:80x".format(address),PARAMETER),("tcp://{0}:65536".format(address),PARAMETER),("tcp://nowhere.invalid:80",NOTFOUND)):
        Check(name,Open(name),wanted)

PARTS = { "late":Late,"tcp":TCP }

def Main():
    global link,address
    args = sys.argv[1:]
    onPC = "-r" in args
    link = control.Link(control.RUNTIME_PORT if onPC else control.DEFAULT_PORT,False)
    if not onPC:                                                                # (No packet is sent by this.)
        s = socket.socket(socket.AF_INET,socket.SOCK_DGRAM);s.connect(("192.0.2.1",9));address = s.getsockname()[0];s.close()
    try:
        link.Command("PAUSE")
        for part in [a for a in args if a != "-r"] or PARTS:
            ESP(CLOSEALL)
            PARTS[part]()
        ESP(CLOSEALL);link.Command("RESET","1");link.Command("RESUME")
    finally:
        link.Close()
    print("Network : {0} passed, {1} failed".format(passed,failed))
    return 1 if failed or not passed else 0

if __name__ == "__main__":
    sys.exit(Main())
