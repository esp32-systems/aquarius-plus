include ../environment/system.make
APPNAME = aquarius
CPU_DEBUGGER = 1
#
#       The ROMs are built in, as C arrays made from the files in documents/reference.
#
ROMSOURCE = $(CURDIR)/aquarius_roms.c
ROMFILES = $(addprefix $(ROOTDIR)../documents/reference/,fpgarom.bin boot.bin default.chr latin1b.chr sysrom.bin sysrom_s2.bin ptplay.bin)
RUNDEPS = $(ROMSOURCE)
include $(BUILDENVDIR)board.make

$(ROMSOURCE): $(ROMFILES) $(ROOTDIR)scripts/mkroms.py
	$(PYTHON) $(ROOTDIR)scripts/mkroms.py $@ $(ROMFILES)

prepare: $(ROMSOURCE)
