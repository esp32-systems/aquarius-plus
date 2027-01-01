# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      Makefile
#       Purpose :   Tests the sound, on the PC : make, or make PARTS="ay mix"
#       Date :      23rd December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
# *******************************************************************************************

C = ../../components
BUILD = build
SOURCES = sound.c $(C)/ay8910/src/ay8910.c $(C)/aquarius/src/aquarius_sound.c
INCLUDES = -DRUNTIME $(patsubst %,-I%,$(wildcard $(C)/*/include)) $(patsubst %,-I%,$(wildcard ../../shared/systems/*/include ../../shared/parts/*/include)) -I../../shared/runtime/include

test: $(BUILD)/sound
	$(BUILD)/sound $(PARTS)

$(BUILD)/sound: $(SOURCES) $(wildcard $(C)/ay8910/include/*.h)
	mkdir -p $(BUILD)
	$(CC) -O2 -Wall -Werror $(INCLUDES) -o $@ $(SOURCES) -lm

clean:
	rm -rf $(BUILD)
