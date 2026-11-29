.RECIPEPREFIX = >
 
OO_PS4_TOOLCHAIN ?= /opt/ps4

VERSION := v0.01
 
ifeq ($(origin CXX),default)
CXX := clang++
endif
 
PS4_BIN := $(OO_PS4_TOOLCHAIN)/bin/linux
CREATE_FSELF := $(PS4_BIN)/create-fself
LINK_SCRIPT := $(OO_PS4_TOOLCHAIN)/link.x
CRTLIB := $(OO_PS4_TOOLCHAIN)/lib/crtlib.o
 
ifeq ($(origin LD),default)
LD := ld.lld
endif
 
TARGET := proxy-$(VERSION)-loaded
 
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
    -std=c++17 \
    -DMENU_VERSION_STR=\"$(VERSION)\"
 
LDFLAGS := \
    -m elf_x86_64 \
    -pie \
    --script $(LINK_SCRIPT) \
    --eh-frame-hdr \
    -L$(OO_PS4_TOOLCHAIN)/lib
 
LIBS := \
    -lkernel \
    -lc
 
.PHONY: all clean smoke check

all: $(TARGET).prx

smoke: prx-load-test.prx

check: all smoke $(TARGET).oelf
> @set -eu; \
>   init=$$(nm -n $(TARGET).elf | awk '$$3 == "MenuStart" { print $$1 }'); \
>   fini=$$(nm -n $(TARGET).elf | awk '$$3 == "MenuStop" { print $$1 }'); \
>   test -n "$$init" && test -n "$$fini"; \
>   actual_init=$$(readelf -Wd $(TARGET).oelf | awk '$$2 == "(INIT)" { print $$3 }'); \
>   actual_fini=$$(readelf -Wd $(TARGET).oelf | awk '$$2 == "(FINI)" { print $$3 }'); \
>   test "$$actual_init" = "$$(printf '0x%x' "0x$$init")"; \
>   test "$$actual_fini" = "$$(printf '0x%x' "0x$$fini")"; \
>   echo "PASS: packaged menu DT_INIT and DT_FINI match MenuStart and MenuStop"
> python3 smoke/verify_packaged.py prx-load-test.prx

build/prx-load-test.o: smoke/prx_load_test.cpp | build
> $(CXX) $(CFLAGS) -MMD -MP -Werror -c $< -o $@

prx-load-test.elf: build/prx-load-test.o $(CRTLIB) $(LINK_SCRIPT) Makefile
> $(LD) $(LDFLAGS) --init=PrxLoadTestStart --entry=PrxLoadTestStart \
>   -o $@ $< $(CRTLIB) -lkernel

prx-load-test.prx: prx-load-test.elf
> $(CREATE_FSELF) --in=$< --out=prx-load-test.oelf --lib=$@ \
>   --paid 0x3800000000000011

build:
> mkdir -p build

build/%.o: src/%.cpp | build
> $(CXX) $(CFLAGS) -MMD -MP -c $< -o $@

-include $(OBJS:.o=.d) build/prx-load-test.d
 
$(TARGET).elf: $(OBJS) $(CRTLIB) $(LINK_SCRIPT) Makefile
> $(LD) $(LDFLAGS) --init=MenuStart --fini=MenuStop --entry=MenuStart \
>   -o $@ $(OBJS) $(CRTLIB) $(LIBS)
 
$(TARGET).prx $(TARGET).oelf &: $(TARGET).elf
> readelf -WS $< | grep -E '[[:space:]]\.data\.sce_module_param[[:space:]]'
> $(CREATE_FSELF) \
>   --in=$< \
>   --out=$(TARGET).oelf \
>   --lib=$(TARGET).prx \
>   --paid 0x3800000000000011
 
clean:
> rm -rf build $(TARGET).elf $(TARGET).oelf $(TARGET).prx \
>   prx-load-test.elf prx-load-test.oelf prx-load-test.prx