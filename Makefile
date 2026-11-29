
OO_PS4_TOOLCHAIN ?= /opt/ps4

CC ?= clang
CXX ?= clang++
LD ?= ld.lld

PSBC ?= tools/psbc/zig-out/bin/psbc
GLSLANG ?= glslangValidator

TARGET := menu

PS4_BIN := $(OO_PS4_TOOLCHAIN)/bin/linux
CREATE_FSELF := $(PS4_BIN)/create-fself
LINK_SCRIPT := $(OO_PS4_TOOLCHAIN)/link.x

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
    -L$(OO_PS4_TOOLCHAIN)/lib \
    -L$(OO_PS4_TOOLCHAIN)/lib/c++

LIBS := \
    -lSceGnm \
    -lScePad \
    -lSceVideoOut \
    -lSceSysmodule \
    -lkernel \
    -lc

.PHONY: all clean

all: $(TARGET).prx

build:
	mkdir -p build

# Compile GLSL vertex shader into SPIR-V,
# then convert SPIR-V into a PS4 shader binary.
build/vs_sb.h: src/shaders/vs.glsl | build
	$(GLSLANG) -V --target-env vulkan1.1 -S vert -o build/vs.spv $<
	$(PSBC) -s vertex build/vs.spv build/vs.sb
	xxd -i build/vs.sb | sed 's/build_vs_sb/vs_sb/g' > $@

# Compile GLSL fragment shader into SPIR-V,
# then convert SPIR-V into a PS4 shader binary.
build/ps_sb.h: src/shaders/ps.glsl | build
	$(GLSLANG) -V --target-env vulkan1.1 -S frag -o build/ps.spv $<
	$(PSBC) -s fragment build/ps.spv build/ps.sb
	xxd -i build/ps.sb | sed 's/build_ps_sb/ps_sb/g' > $@

build/%.o: src/%.cpp build/vs_sb.h build/ps_sb.h | build
	$(CC) $(CFLAGS) -c $< -o $@

$(TARGET).elf: $(OBJS)
	$(LD) $(LDFLAGS) -o $@ $^ $(LIBS)

$(TARGET).prx: $(TARGET).elf
	$(CREATE_FSELF) \
		--in=$(TARGET).elf \
		--out=$(TARGET).oelf \
		--obj=$(TARGET).oelf \
		--lib=$@

clean:
	rm -rf build $(TARGET).elf $(TARGET).oelf $(TARGET).prx
