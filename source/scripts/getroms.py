# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      getroms.py
#       Purpose :   Gets the Aquarius+'s ROMs from its own project, if they are the right ones.
#       Date :      25th December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
# *******************************************************************************************
#
#       python3 getroms.py [directory]
#
#       The directory is build/roms/aquarius-plus if not given, where the PC's emulator looks as well as in
#       /systems/roms/aquarius-plus on its storage. "control.py roms" sends them from there to the SD card. Nothing is
#       written unless all are right. See documents/roms.md.
#
#       All but one are in romfs.bin, compressed, as romfsgen.py there makes it. The FPGA's boot ROM is
#       the bytes in rom.v.
#
import hashlib,lzma,os,re,struct,sys,urllib.request

TARGET = os.path.join(os.path.dirname(os.path.abspath(__file__)),"../../build/roms/aquarius-plus")
SOURCE = "https://raw.githubusercontent.com/fvdhoef/aquarius-plus/e78f4c0/System/"
ROMS = {                                                                        # SHA-256 of each
    "fpgarom.bin":"be0cb50e73ad10d3ac16bc238b1a463987178de363d4ce3c63e1a47ad8cffefb",
    "boot.bin":"adb19b57b5ba62829dad4b17be22cb20c6378c7b29aec51609b5e4f3baab4591",
    "sysrom.bin":"0a42821a91590c9c352c7a92d4e18e33e2dbff678d8064ebf18e4f0e5855a2e3",
    "sysrom_s2.bin":"277b2655a0599861302e6ec86b027c65a29e284fe7aadc296c4570498ab0e249",
    "default.chr":"0bf4b08b4514f2c437d6f00e13499b6dab0e771c937ea2675df3ec52c8d9f29e",
    "latin1b.chr":"806ddffedf1600899a06758d6b3b654a3964d899c8f1e0001d663bee744d38cd",
    "ptplay.bin":"ba8a19525893419d050c6c99410b2a6878cee5a04da38fe563d7fb99d1feba11",
}

def Read(name):
    with urllib.request.urlopen(SOURCE + name,timeout = 30) as f: return f.read()

def Files(romfs):                                                               # The files in romfs.bin, by name
    files,at = {},0
    while romfs[at] != 0:
        size,offset,length,_,_,packed = struct.unpack_from("<BIIHHI",romfs,at)
        name = romfs[at + 17:at + size].rstrip(b"\0").decode()
        files[name] = lzma.decompress(romfs[offset:offset + packed])[:length]
        at += size
    return files

def Get():
    files = Files(Read("rom_src/romfs.bin"))
    rom = bytearray(256)
    for a,d in re.findall(r"8'h(\w\w): *rddata <= 8'h(\w\w);",Read("fpga_cores/aqplus/src/rom.v").decode()): rom[int(a,16)] = int(d,16)
    files["fpgarom.bin"] = bytes(rom)
    return files

def Main(target):
    files = Get()
    for name,sha in ROMS.items():
        if hashlib.sha256(files.get(name,b"")).hexdigest() != sha: sys.exit("{0} isn't the right ROM".format(name))
    os.makedirs(target,exist_ok = True)
    for name in ROMS:
        with open(os.path.join(target,name),"wb") as f: f.write(files[name])
    print("{0} ROMs, in {1}".format(len(ROMS),target))

if __name__ == "__main__": Main(sys.argv[1] if len(sys.argv) > 1 else TARGET)
