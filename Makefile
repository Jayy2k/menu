# ---------------------------------------------------------------------------
# GoldHEN PRX plugin - GTA V mod menu
# Recipe corrected against GoldHEN_Plugins_SDK/Makefile (VERIFIED) and
# OpenOrbis include layout (VERIFIED). NOT COMPILED.
#
# Required env: OO_PS4_TOOLCHAIN
# Optional:     GOLDHEN_SDK (only for -DPRX_GOLDHEN_FLAT_INCLUDE builds)
# Output:       proxy-v0.01.prx
# ---------------------------------------------------------------------------

TOOLCHAIN ?= $(OO_PS4_TOOLCHAIN)
GH_SDK    ?= $(GOLDHEN_SDK)

TARGET   := proxy-v0.01
BUILD    := build
SRCS     := $(wildcard src/*.cpp)
OBJS     := $(patsubst src/%.cpp,$(BUILD)/%.o,$(SRCS))

UNAME_S  := $(shell uname -s)
ifeq ($(UNAME_S),Darwin)
  CCX    := /usr/local/opt/llvm/bin/clang++
  LD     := /usr/local/opt/llvm/bin/ld.lld
  CDIR   := macos
else
  CCX    := clang++
  LD     := ld.lld
  CDIR   := linux
endif

# libc++ path VERIFIED from GoldHEN_Plugins_SDK/Makefile.
# GoldHEN headers after `make install` live in $(TOOLCHAIN)/include/GoldHEN,
# so <GoldHEN/Detour.h> resolves via -isystem $(TOOLCHAIN)/include.
# If you build against the SDK repo checkout instead, add
#   -DPRX_GOLDHEN_FLAT_INCLUDE -I$(GH_SDK)/include
CXXFLAGS := --target=x86_64-pc-freebsd12-elf -std=c++17 -O2 -Wall -Wextra \
            -fPIC -funwind-tables -fno-exceptions -fno-rtti \
            -isysroot $(TOOLCHAIN) \
            -isystem $(TOOLCHAIN)/include \
            -isystem $(TOOLCHAIN)/include/c++/v1 \
            -Isrc

# Link order mirrors the SDK Makefile: objects first, then crtprx.o.
# -lGoldHEN_Hook is required here (the SDK Makefile builds that lib itself).
LDFLAGS := -m elf_x86_64 -pie \
           --script $(TOOLCHAIN)/link.x \
           -e _init --eh-frame-hdr \
           -L$(TOOLCHAIN)/lib

LIBS := -lSceLibcInternal -lGoldHEN_Hook -lkernel -lSceSysmodule

.PHONY: all clean check dirs

all: $(TARGET).prx

dirs:
	@mkdir -p $(BUILD)

$(BUILD)/%.o: src/%.cpp | dirs
	$(CCX) $(CXXFLAGS) -c $< -o $@

$(BUILD)/$(TARGET).elf: $(OBJS) | dirs
	$(LD) $(OBJS) $(TOOLCHAIN)/lib/crtprx.o -o $@ $(LDFLAGS) $(LIBS)

$(TARGET).prx: $(BUILD)/$(TARGET).elf
	$(TOOLCHAIN)/bin/$(CDIR)/create-fself \
	    -in=$< -out=$(BUILD)/$(TARGET).oelf \
	    --lib=proxy-v0.01.prx --paid 0x3800000000000011
	@cp $(BUILD)/$(TARGET).oelf $(TARGET).prx
	@echo "built: $(TARGET).prx"

check: $(BUILD)/$(TARGET).elf
	@echo "--- dynamic symbols ---"
	@llvm-readelf --dyn-syms $< | grep -E 'g_pluginName|g_pluginDesc|g_pluginAuth|g_pluginVersion|plugin_load|plugin_unload' || \
	    (echo "MISSING EXPORT"; exit 1)
	@echo "--- undefined symbols ---"
	@llvm-readelf --dyn-syms $< | grep ' UND ' || true

clean:
	rm -rf $(BUILD) $(TARGET).prx