# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      mkroms.py
#       Purpose :   Make the C source file of the ROMs built in to the emulator.
#       Date :      23rd December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
# *******************************************************************************************
#
#       python3 mkroms.py <C file> <ROM file> ...
#
#       Each ROM is an array, and aquariusROMs[] is a list of them (AQROM, in
#       aquarius_module.h), ended by one with no name. A ROM keeps its file name, as most of
#       them are the ESP32's built in files (esp:sysrom.bin).
#
import os,sys

roms = sys.argv[2:]
with open(sys.argv[1],"w") as f:
    f.write("//\n//      Made from the files in documents/reference by mkroms.py : do not edit.\n//\n")
    f.write("#include \"aquarius_module.h\"\n\n")
    for n,rom in enumerate(roms):
        data = open(rom,"rb").read()
        f.write("static const uint8_t rom{0}[{1}] = {{                       // {2}\n".format(n,len(data),os.path.basename(rom)))
        for i in range(0,len(data),16):
            f.write("    " + ",".join("0x{0:02x}".format(b) for b in data[i:i + 16]) + ",\n")
        f.write("};\n\n")
    f.write("const AQROM aquariusROMs[] = {\n")
    for n,rom in enumerate(roms):
        f.write("    {{ \"{0}\",rom{1},{2} }},\n".format(os.path.basename(rom),n,os.path.getsize(rom)))
    f.write("    { NULL,NULL,0 }\n};\n")
