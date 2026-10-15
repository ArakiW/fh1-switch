#!/usr/bin/env bash
# audit-control.sh - CONTROL build using devkitPro's canonical switch_rules
# pattern (base_rules compile + switch_rules link + elf2nro), no extra flags.
# Plus: __nx_heap_size absolute-symbol forensics.
set -uo pipefail
cd "$(dirname "$0")"
export DEVKITPRO=/opt/devkitpro
export DEVKITARM=${DEVKITPRO}/devkitA64
export PATH=$DEVKITARM/bin:/opt/devkitpro/tools/bin:$PATH

rm -rf build/control
mkdir -p build/control/source build/control/out

cat > build/control/source/hello.c << 'EOF'
#include <stdio.h>
#include <switch.h>
int main(int argc, char* argv[]) {
    (void)argc; (void)argv;
    consoleInit(NULL);
    printf("hello from switch-pinyon-host demo (with nacp)\n");
    printf("press HOME to exit\n");
    while (appletMainLoop()) { padUpdate(nullptr); }
    consoleExit(nullptr);
    return 0;
}
EOF

cat > build/control/Makefile << 'EOF'
ifeq ($(strip $(DEVKITPRO)),)
$(error "Please set DEVKITPRO in your environment. export DEVKITPRO=<path to>devkitpro")
endif

TOPDIR ?= $(CURDIR)
include $(DEVKITPRO)/libnx/switch_rules

TARGET   := hello-control
BUILD    := out
SOURCES  := source
INCLUDES := include

APP_TITLE   := Hello Switch
APP_AUTHOR  := FH1-Switch
APP_VERSION := 1.0
APPID       := 0x0100000000001001

ARCH := -march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft

export OUTPUT := $(CURDIR)/$(TARGET)
export TOPDIR := $(CURDIR)
export VPATH := $(CURDIR)/source
export DEPSDIR := $(CURDIR)/out

CFILES := $(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.c)))
export LD := $(CC)
export OFILES := $(CFILES:.c=.o)
# canonical template pattern: LIBDIRS supplies both -I<lib>/include and -L<lib>/lib
LIBDIRS := $(LIBNX)
export INCLUDE := $(foreach dir,$(INCLUDES),-I$(CURDIR)/$(dir)) \
                  $(foreach dir,$(LIBDIRS),-I$(dir)/include) \
                  -I$(CURDIR)/$(BUILD)
export LIBPATHS := $(foreach dir,$(LIBDIRS),-L$(dir)/lib)
export LIBS := -lnx

CFLAGS := -g -Wall -O2 -ffunction-sections $(ARCH) $(DEFINES)
CFLAGS += $(INCLUDE) -D__SWITCH__
CXXFLAGS := $(CFLAGS) -fno-exceptions
ASFLAGS := -g $(ARCH)
LDFLAGS  = -specs=$(DEVKITPRO)/libnx/switch.specs $(ARCH) -Wl,-Map,$(notdir $*.map)
# Two deviations from the stock template, both REQUIRED to link in this image
# (devkitA64 15.2.0 + this libnx):
#  1) -fPIE on the LINK line: without it ld fails with
#     "read-only segment has dynamic relocations" (verified).
#  2) -z nopack-relative-relocs: switch.specs enables -z pack-relative-relocs
#     and lld 15.2.0 then also fails with "read-only segment has dynamic
#     relocations" (verified).
LDFLAGS += -fPIE -Wl,-z,nopack-relative-relocs

.DEFAULT_GOAL := all
.PHONY: all clean
all: $(OFILES) $(OUTPUT).elf $(OUTPUT).nro

clean:
	@rm -fr $(BUILD) $(OUTPUT).nro $(OUTPUT).nacp $(OUTPUT).elf

-include $(DEPSDIR)/.d
EOF

echo "=============== 1. CONTROL BUILD (switch_rules link, no --nacp) ==============="
make -C build/control 2>&1 | tail -12

C=build/control/hello-control
H=build/hello-nacp.elf

echo
echo "=============== 2. SIZES ==============="
ls -la $C.elf $C.nro $H build/hello-with-nacp.nro 2>&1 | sed 's/  */ /g'

echo
echo "=============== 3. DYNAMIC TAGS / RELOCS ==============="
echo "[audited]"; aarch64-none-elf-readelf -dW $H 2>/dev/null | grep -iE "RELR|RELA|REL |FLAGS|TEXTREL" || echo "  (none)"
echo "[control]"; aarch64-none-elf-readelf -dW $C.elf 2>/dev/null | grep -iE "RELR|RELA|REL |FLAGS|TEXTREL" || echo "  (none)"
echo "--- reloc types (audited) ---"; aarch64-none-elf-readelf -rW $H 2>/dev/null | grep R_AARCH64 | awk '{print $3}' | sort | uniq -c
echo "--- reloc types (control) ---"; aarch64-none-elf-readelf -rW $C.elf 2>/dev/null | grep R_AARCH64 | awk '{print $3}' | sort | uniq -c
echo "--- program headers (control) ---"
aarch64-none-elf-readelf -lW $C.elf 2>/dev/null | sed -n '/Program Headers/,/^$/p'
echo "--- entry/type ---"
aarch64-none-elf-readelf -h $C.elf 2>/dev/null | grep -E "Type|Entry"

echo
echo "=============== 4. .nx-module-name ==============="
echo "[audited]"; aarch64-none-elf-objdump -s -j .nx-module-name $H 2>/dev/null | tail -3
echo "[control]"; aarch64-none-elf-objdump -s -j .nx-module-name $C.elf 2>/dev/null | tail -3 || true
aarch64-none-elf-readelf -SW $C.elf 2>/dev/null | grep -i "nx-module" || echo "  [control] NO .nx-module-name section"

echo
echo "=============== 5. SYMBOLS ==============="
printf "%-20s %-10s %-10s\n" SYMBOL AUDITED CONTROL
for s in __libnx_init __libnx_exit __appInit __appExit __system_argv __nx_module_name _start __libc_init_array __nx_module_id __system_argc __nx_heap_size __nx_mod0 __nx_dynamic; do
  a=$(aarch64-none-elf-nm $H     2>/dev/null | grep -E "^[0-9a-f]+ [a-zA-Z] ${s}$" | awk '{print $1}')
  b=$(aarch64-none-elf-nm $C.elf 2>/dev/null | grep -E "^[0-9a-f]+ [a-zA-Z] ${s}$" | awk '{print $1}')
  printf "%-20s %-10s %-10s\n" "$s" "${a:-ABSENT}" "${b:-ABSENT}"
done
echo "--- __nx_heap_size (audited, -S = addr size, A=absolute) ---"
aarch64-none-elf-nm -S $H 2>/dev/null | grep -i heap_size
echo "--- __nx_heap_size (control) ---"
aarch64-none-elf-nm -S $C.elf 2>/dev/null | grep -i heap_size || echo "  (control: ABSENT from symtab)"

echo
echo "=============== 6. __nx_heap_size ACCESS PATH ==============="
for f in $H $C.elf; do
  echo "--- $f ---"
  aarch64-none-elf-objdump -d $f 2>/dev/null | awk '/<__libnx_initheap>:/{p=1} p{print} p&&/ret/{c++; if(c>2) exit}' | head -22
done

echo
echo "=============== 7. RELATIVE RELOC WITH ADDEND 0x20000000 (audited) ==============="
aarch64-none-elf-readelf -rW $H 2>/dev/null | grep -iE "20000000" | head -10 || echo "  none"
echo "--- reloc targeting 0x20568 (the GOT slot __libnx_initheap reads) ---"
aarch64-none-elf-readelf -rW $H 2>/dev/null | grep -E "^\s*0000000000020568" || echo "  no direct reloc listed"
echo "--- control: any absolute syms / heap-size relocs ---"
aarch64-none-elf-nm $C.elf 2>/dev/null | grep -E " [Aa] " | head

echo
echo "=============== 8. SECTION LAYOUT DIFF ==============="
aarch64-none-elf-objdump -h $H     | sed -n '/Sections:/,$p' > /tmp/h.txt
aarch64-none-elf-objdump -h $C.elf | sed -n '/Sections:/,$p' > /tmp/c.txt
diff -u /tmp/h.txt /tmp/c.txt | head -60 || true

echo
echo "=============== 9. CONTROL NRO ==============="
python3 - $C.nro << 'PY'
import struct,sys
d=open(sys.argv[1],'rb').read()
u32=lambda o: struct.unpack_from('<I',d,o)[0]
print("filesize=0x%x  nro_size=0x%x  magic=%r  flags=0x%x"%(len(d),u32(0x18),d[0x10:0x14],u32(0x1c)))
print("text off=0x%x sz=0x%x | ro off=0x%x sz=0x%x | data off=0x%x sz=0x%x | bss=0x%x"%(
  u32(0x20),u32(0x24),u32(0x28),u32(0x2c),u32(0x30),u32(0x34),u32(0x38)))
p=d.find(b'ASET'); print("ASET:", "none" if p<0 else "at 0x%x"%p)
PY

echo
echo "=============== DONE ==============="
