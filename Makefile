# ---------------------------------------------------------------------------
# GoldHEN PRX plugin - output: untitled.prx
# NOT COMPILED. Recipe per GoldHEN_Plugins_SDK Makefile conventions.
# Required env: OO_PS4_TOOLCHAIN   Optional: GOLDHEN_SDK
# ---------------------------------------------------------------------------
TOOLCHAIN ?= $(OO_PS4_TOOLCHAIN)
GH_SDK    ?= $(GOLDHEN_SDK)

TARGET   := untitled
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

CXXFLAGS := --target=x86_64-pc-freebsd12-elf -std=c++17 -O2 -Wall -Wextra \
            -fPIC -funwind-tables -fno-exceptions -fno-rtti \
            -isysroot $(TOOLCHAIN) \
            -isystem $(TOOLCHAIN)/include \
            -isystem $(TOOLCHAIN)/include/c++/v1 \
            -Isrc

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
	    --lib=untitled.prx --paid 0x3800000000000011
	@cp $(BUILD)/$(TARGET).oelf $(TARGET).prx
	@echo "built: $(TARGET).prx"

check: $(BUILD)/$(TARGET).elf
	@echo "--- required exports ---"
	@llvm-readelf --dyn-syms $< | grep -E 'g_pluginName|g_pluginDesc|g_pluginAuth|g_pluginVersion|plugin_load|plugin_unload' || \
	    (echo "MISSING EXPORT"; exit 1)
	@echo "--- undefined symbols ---"
	@llvm-readelf --dyn-syms $< | grep ' UND ' || true

clean:
	rm -rf $(BUILD) $(TARGET).prx