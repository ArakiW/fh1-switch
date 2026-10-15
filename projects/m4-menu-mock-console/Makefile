# projects/m4-menu-mock-console/Makefile
#
# Recipe adapted from AC-SWITCH (E:\AI\AC-SWITCH\runtime\platform\
# switch\CMakeLists.txt + cmake/switch.toolchain.cmake) so the .nro
# uses the same devkitPro / libnx toolchain the user already trusts
# for real-Switch deployment. The deko3d dependency is intentionally
# dropped — see source/menu_mock_console.cpp header for the why.
#
# Usage:
#   make                 # build via host (assumes devkitPro on PATH)
#   make docker-build    # build inside ac-switch-builder:latest
#   make clean

# --- devkitPro layout (matches AC-SWITCH toolchain.cmake defaults) -----
DEVKITPRO      ?= /opt/devkitpro
DEVKITARM_BIN  := $(DEVKITPRO)/devkitA64/bin

CC      := $(DEVKITARM_BIN)/aarch64-none-elf-g++
LD      := $(DEVKITARM_BIN)/aarch64-none-elf-ld
AR      := $(DEVKITARM_BIN)/aarch64-none-elf-ar

LIBNX_INC := $(DEVKITPRO)/libnx/include
LIBNX_LIB := $(DEVKITPRO)/libnx/lib

# --- build dirs ---------------------------------------------------------
BUILD  := build
SRC    := source/menu_mock_console.cpp
TARGET := $(BUILD)/m4-menu-mock-console.elf
NRO    := $(BUILD)/m4-menu-mock-console.nro

# --- flags (mirrors AC-SWITCH for -specs/-pie/-relocs) ----------------
COMMON_CFLAGS := \
    -std=c++17 \
    -O2 \
    -fPIE \
    -Wall -Wextra \
    -D__SWITCH__ \
    -I$(LIBNX_INC)

LDFLAGS := \
    -pie \
    -specs=$(DEVKITPRO)/libnx/switch.specs \
    -L$(LIBNX_LIB) \
    -lnx \
    -z nopack-relative-relocs \
    -Wl,--defsym=__nx_heap_size=0x20000000

# --- targets -----------------------------------------------------------
all: $(NRO)

$(BUILD):
	@mkdir -p $@

$(TARGET): $(SRC) | $(BUILD)
	@echo "  CC  $<"
	$(CC) $(COMMON_CFLAGS) -c $< -o $(BUILD)/menu_mock_console.o
	@echo "  LD  $@"
	$(CC) $(COMMON_CFLAGS) $(BUILD)/menu_mock_console.o -o $@ $(LDFLAGS)

$(NRO): $(TARGET) | $(BUILD)
	@echo "  ELF2NRO $@"
	@ELF2NRO=$(DEVKITPRO)/tools/bin/elf2nro; \
	if [ ! -x "$$ELF2NRO" ]; then \
	  echo "elf2nro not at $$ELF2NRO"; exit 2; \
	fi; \
	"$$ELF2NRO" $(TARGET) $(NRO) --nro-name=m4-menu-mock-console
	@echo "  Built $@"
	@ls -l $(NRO)

clean:
	rm -rf $(BUILD)

# --- convenience: build inside ac-switch-builder:latest -----------------
docker-build:
	docker run --rm \
	  -v "$(CURDIR)":/project \
	  -w /project \
	  ac-switch-builder:latest \
	  bash -lc 'make clean && make'

.PHONY: all clean docker-build