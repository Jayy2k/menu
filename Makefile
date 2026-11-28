OO_PS4_TOOLCHAIN ?= /opt/ps4
PSBC             := $(OO_PS4_TOOLCHAIN)/bin/psbc
CC               := $(OO_PS4_TOOLCHAIN)/bin/clang
LD               := $(OO_PS4_TOOLCHAIN)/bin/ld.lld
CREATE_FSELF     := $(OO_PS4_TOOLCHAIN)/bin/create-fself
CREATE_PRX       := $(OO_PS4_TOOLCHAIN)/bin/create-prx

TARGET := menu
SRCS   := $(wildcard src/*.cpp)
OBJS   := $(patsubst src/%.cpp,build/%.o,$(SRCS))

CFLAGS  := --target=x86_64-pc-freebsd12-elf -fPIC -funwind-tables -fno-exceptions -fno-rtti \
           -isysroot $(OO_PS4_TOOLCHAIN) -I$(OO_PS4_TOOLCHAIN)/include -Isrc -O2 -Wall -std=c++17
LDFLAGS := -m elf_x86_64 -pie --script $(OO_PS4_TOOLCHAIN)/bin/link.x --eh-frame-hdr \
           -L$(OO_PS4_TOOLCHAIN)/lib -L$(OO_PS4_TOOLCHAIN)/lib/c++

LIBS := -lSceGnm -lScePad -lSceVideoOut -lSceSysmodule -lkernel -lc

all: $(TARGET).prx

build:
	@mkdir -p build

build/vs_sb.h: src/shaders/vs.glsl | build
	$(PSBC) --PSSL --vertex --sce-si -o build/vs.sb $<
	xxd -i build/vs.sb | sed 's/build_vs_sb/vs_sb/g' > $@

build/ps_sb.h: src/shaders/ps.glsl | build
	$(PSBC) --PSSL --pixel --sce-si -o build/ps.sb $<
	xxd -i build/ps.sb | sed 's/build_ps_sb/ps_sb/g' > $@

build/%.o: src/%.cpp build/vs_sb.h build/ps_sb.h | build
	$(CC) $(CFLAGS) -c $< -o $@

$(TARGET).elf: $(OBJS)
	$(LD) $(LDFLAGS) -o $@ $^ $(LIBS)

$(TARGET).prx: $(TARGET).elf
	$(CREATE_FSELF) --in=$(TARGET).elf --out=$(TARGET).oelf --obj=$(TARGET).oelf --lib=$@

clean:
	rm -rf build $(TARGET).elf $(TARGET).oelf $(TARGET).prx

.PHONY: all clean