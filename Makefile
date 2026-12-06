# make       builds bin/golden_path.prx (Linux, clang, ld.lld, OpenOrbis, GoldHEN Plugins SDK)
# make test  builds and runs the host tests with the system C compiler
TARGET    := golden_path
BUILD     := build
BIN       := bin

TOOLCHAIN := $(OO_PS4_TOOLCHAIN)
GH_SDK    := $(GOLDHEN_SDK)

CC      := clang
LD      := ld.lld
HOST_CC ?= cc

SOURCES := $(wildcard src/*.c src/menu/*.c src/render/*.c)
HEADERS := $(wildcard src/*.h src/menu/*.h src/render/*.h)
OBJECTS := $(patsubst src/%.c,$(BUILD)/ps4/%.o,$(SOURCES))

CFLAGS  := --target=x86_64-pc-freebsd12-elf -fPIC -funwind-tables -O2 -Wall -Werror \
           -D__USE_PRINTF__ -isysroot $(TOOLCHAIN) -isystem $(TOOLCHAIN)/include \
           -I$(GH_SDK)/include -iquote src
LDFLAGS := -m elf_x86_64 -pie --script $(TOOLCHAIN)/link.x -e _init --eh-frame-hdr \
           -L$(TOOLCHAIN)/lib -L$(GH_SDK) \
           -lSceLibcInternal -lGoldHEN_Hook -lkernel -lSceSysmodule

# Everything that does not touch the console, plus a fake game layer.
TEST_SOURCES := tests/test_menu.c tests/game_fake.c src/fc4_features.c \
                $(wildcard src/menu/*.c) src/render/render_text.c src/render/drawlist.c \
                src/render/quads.c src/render/font.c src/render/font_data.c \
                src/render/anim.c
TEST_FLAGS   := -std=c11 -O1 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
                -fno-omit-frame-pointer -iquote src -DSOLO_SETTLE_TICKS=1

all: $(BIN)/$(TARGET).prx

$(BUILD)/ps4/%.o: src/%.c $(HEADERS)
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c -o $@ $<

$(BIN)/$(TARGET).prx: $(OBJECTS)
	@mkdir -p $(BIN) $(BUILD)
	$(LD) $(GH_SDK)/build/crtprx.o $(OBJECTS) -o $(BUILD)/$(TARGET).elf $(LDFLAGS)
	$(TOOLCHAIN)/bin/linux/create-fself -in=$(BUILD)/$(TARGET).elf -out=$(BUILD)/$(TARGET).oelf --lib=$@ --paid 0x3800000000000011
	cp $@ $(BIN)/$(TARGET).sprx

test: $(TEST_SOURCES) $(HEADERS) tests/game_fake.h
	@mkdir -p $(BUILD)
	$(HOST_CC) $(TEST_FLAGS) -o $(BUILD)/test_menu $(TEST_SOURCES)
	cd $(BUILD) && ./test_menu

clean:
	rm -rf $(BUILD) $(BIN)

.PHONY: all test clean
