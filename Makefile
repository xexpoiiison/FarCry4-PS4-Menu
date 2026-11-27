# Builds fc4_menu.prx. Needs Linux, clang, ld.lld, OpenOrbis and the GoldHEN Plugins SDK.
TARGET    := fc4_menu
BUILD     := build
BIN       := bin

TOOLCHAIN := $(OO_PS4_TOOLCHAIN)
GH_SDK    := $(GOLDHEN_SDK)

CC := clang
LD := ld.lld

SOURCES := $(wildcard src/*.c)
OBJECTS := $(patsubst src/%.c,$(BUILD)/%.o,$(SOURCES))

CFLAGS  := --target=x86_64-pc-freebsd12-elf -fPIC -funwind-tables -O2 -Wall \
           -D__USE_PRINTF__ -isysroot $(TOOLCHAIN) -isystem $(TOOLCHAIN)/include \
           -I$(GH_SDK)/include -Isrc
LDFLAGS := -m elf_x86_64 -pie --script $(TOOLCHAIN)/link.x -e _init --eh-frame-hdr \
           -L$(TOOLCHAIN)/lib -L$(GH_SDK) \
           -lSceLibcInternal -lGoldHEN_Hook -lkernel -lSceSysmodule

all: $(BIN)/$(TARGET).prx

$(BUILD) $(BIN):
	mkdir -p $@

$(BUILD)/%.o: src/%.c $(wildcard src/*.h) | $(BUILD)
	$(CC) $(CFLAGS) -c -o $@ $<

$(BIN)/$(TARGET).prx: $(OBJECTS) | $(BIN)
	$(LD) $(GH_SDK)/build/crtprx.o $(OBJECTS) -o $(BUILD)/$(TARGET).elf $(LDFLAGS)
	$(TOOLCHAIN)/bin/linux/create-fself -in=$(BUILD)/$(TARGET).elf -out=$(BUILD)/$(TARGET).oelf --lib=$@ --paid 0x3800000000000011

clean:
	rm -rf $(BUILD) $(BIN)

.PHONY: all clean
