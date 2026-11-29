.RECIPEPREFIX = >

OO_PS4_TOOLCHAIN ?= /opt/ps4

CC ?= clang
CXX ?= clang++

PS4_BIN := $(OO_PS4_TOOLCHAIN)/bin/linux
CREATE_FSELF := $(PS4_BIN)/create-fself
LINK_SCRIPT := $(OO_PS4_TOOLCHAIN)/link.x
CRTLIB := $(OO_PS4_TOOLCHAIN)/lib/crtlib.o

# The workflow passes the linker from the OpenOrbis toolchain.
# This is also the default for local builds.
LD := $(PS4_BIN)/ld.lld

TARGET := menu

SRCS := $(wildcard src/*.cpp)
OBJS := $(patsubst src/%.cpp,build/%.o,$(SRCS))

CFLAGS := \
    --target=x86_64-pc-freebsd12-elf \
    -fPIC \
    -funwind-tables \
    -fno-exceptions \
    -fno-rtti \
    -isysroot $(OO_PS4_TOOLCHAIN) \
    -I$(OO_PS4_TOOLCHAIN)/include \
    -Isrc \
    -O2 \
    -Wall \
    -std=c++17

LDFLAGS := \
    -m elf_x86_64 \
    -pie \
    --script $(LINK_SCRIPT) \
    --eh-frame-hdr \
    -L$(OO_PS4_TOOLCHAIN)/lib

LIBS := \
    -lkernel \
    -lc

.PHONY: all clean

all: $(TARGET).prx

build:
> mkdir -p build

build/%.o: src/%.cpp | build
> $(CXX) $(CFLAGS) -c $< -o $@

$(TARGET).elf: $(OBJS)
> $(LD) $(LDFLAGS) -o $@ $^ $(LIBS)

$(TARGET).prx: $(TARGET).elf
> readelf -h $<
> readelf -l $<
> readelf -l $< | grep -q 'LOAD'
> $(CREATE_FSELF) \
>   --in=$< \
>   --out=$(TARGET).oelf \
>   --lib=$@ \
>   --paid 0x3800000000000011

clean:
> rm -rf build $(TARGET).elf $(TARGET).oelf $(TARGET).prx