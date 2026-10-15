#!/usr/bin/env bash
# Decisive test: does the STOCK devkitPro template link at all in this image?
# Also diff the parts of the toolchain that were NEVER compared:
# switch.ld, lld/ld version, crt0/crti/crtbegin, libnx.a
set -uo pipefail
export DEVKITPRO=/opt/devkitpro
export PATH=$DEVKITPRO/devkitA64/bin:$DEVKITPRO/tools/bin:$PATH
mkdir -p /tmp/canon/source

cat > /tmp/canon/source/main.c << 'EOF'
#include <string.h>
#include <stdio.h>
#include <switch.h>

int main(int argc, char* argv[])
{
    consoleInit(NULL);
    printf("Hello World!\n");
    while(appletMainLoop())
    {
        consoleUpdate(NULL);
    }
    return 0;
}
EOF

# Canonical devkitPro Makefile — stock switch_rules, no extra flags.
cat > /tmp/canon/Makefile << 'EOF'
.SUFFIXES:
ifeq ($(strip $(DEVKITPRO)),)
$(error "Please set DEVKITPRO in your environment")
endif

TOPDIR ?= $(CURDIR)
include $(DEVKITPRO)/libnx/switch_rules

TARGET   := hello_world
BUILD    := build
SOURCES  := source
DATA     := data
INCLUDES := include
ROMFS    := romfs

ARCH     := -march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -fPIE
CFLAGS   := -g -Wall -O2 -ffunction-sections $(ARCH) $(DEFINES)
CFLAGS   += $(INCLUDE) -D__SWITCH__
CXXFLAGS := $(CFLAGS) -std=gnu++17 -fno-exceptions -fno-rtti
LDFLAGS  := -specs=$(DEVKITPRO)/libnx/switch.specs -g $(ARCH)
LIBS     := -lnx

LIBDIRS  := $(LIBNX)

ifneq ($(BUILD),$(notdir $(CURDIR)))

export OUTPUT	:=	$(CURDIR)/$(TARGET)
export TOPDIR	:=	$(CURDIR)
export VPATH	:=	$(foreach dir,$(SOURCES),$(CURDIR)/$(dir)) \
					$(foreach dir,$(DATA),$(CURDIR)/$(dir))
export DEPSDIR	:=	$(CURDIR)/$(BUILD)

CFILES		:=	$(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.c)))
CPPFILES	:=	$(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.cpp)))
SFILES		:=	$(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.s)))
BINFILES	:=	$(foreach dir,$(DATA),$(notdir $(wildcard $(dir)/*.*)))

OFILES_BIN	:=	$(addsuffix .o,$(BINFILES))
OFILES_SRC	:=	$(CPPFILES:.cpp=.o) $(CFILES:.c=.o) $(SFILES:.s=.o)
OFILES 	:=	$(OFILES_BIN) $(OFILES_SRC)

export INCLUDE	:=	$(foreach dir,$(INCLUDES),-I$(CURDIR)/$(dir)) \
					$(foreach dir,$(LIBDIRS),-I$(dir)/include)
export LIBPATHS	:=	$(foreach dir,$(LIBDIRS),-L$(dir)/lib)

.PHONY: all clean

all	:	| $(BUILD)
	@$(MAKE) --no-print-directory -C $(BUILD) -f $(CURDIR)/Makefile

$(BUILD):
	@mkdir -p $@

clean:
	@rm -fr $(BUILD) $(ROMFS_FOLDERS) $(TARGET).nro $(TARGET).nacp $(TARGET).elf

else
.PHONY:	all

DEPENDS	:=	$(OFILES:.o=.d)

all	:	$(OUTPUT).nro

$(OUTPUT).nro	:	$(OUTPUT).elf $(OUTPUT).nacp

$(OUTPUT).elf	:	$(OFILES)

-include $(DEPENDS)

endif
EOF

echo "=============================================="
echo "TEST 1: STOCK devkitPro template, ZERO deviations"
echo "=============================================="
cd /tmp/canon
make 2>&1 | tail -25
echo "--- result ---"
if [ -f /tmp/canon/hello_world.nro ]; then
    echo "STOCK TEMPLATE LINKED OK"
    ls -la /tmp/canon/hello_world.nro
    python3 -c "
d=open('/tmp/canon/hello_world.nro','rb').read()
print('size      =',len(d))
print('NRO0@0x10 =',d[0x10:0x14])
print('ASET      =',hex(d.find(b'ASET')) if d.find(b'ASET')>=0 else 'NOT FOUND')
"
else
    echo ">>> STOCK TEMPLATE FAILED TO LINK <<<"
    echo ">>> This means the devkitPro install in this image is BROKEN <<<"
fi

echo ""
echo "=============================================="
echo "TEST 2: toolchain parts that were NEVER compared"
echo "=============================================="
echo "--- ld / lld version ---"
aarch64-none-elf-ld --version 2>&1 | head -2
echo "--- switch.ld checksum ---"
md5sum $DEVKITPRO/libnx/switch.ld
echo "--- switch.specs checksum ---"
md5sum $DEVKITPRO/libnx/switch.specs
echo "--- libnx.a checksum + size ---"
md5sum $DEVKITPRO/libnx/lib/libnx.a
ls -la $DEVKITPRO/libnx/lib/libnx.a
echo "--- crt0 / crti / crtbegin (from libnx.a) ---"
aarch64-none-elf-ar t $DEVKITPRO/libnx/lib/libnx.a 2>/dev/null | grep -iE 'crt|switch' | head -10
echo "--- gcc that is actually used ---"
aarch64-none-elf-gcc -dumpversion 2>&1
aarch64-none-elf-gcc -print-search-dirs 2>&1 | head -3
echo "--- libgcc location (non-PIC risk) ---"
aarch64-none-elf-gcc -mcrt= -print-libgcc-file-name 2>&1
