# projects/m4-menu-mock-v36/Makefile
#
# Recipe adapted from AC-SWITCH release/v36 (nro SHA 8A7C7067...) and the
# v36 source at runtime/platform/switch/{ac_switch_nro,ac_switch_main}.cpp.
# The build flags below are the same ones v36 uses (verified by reading
# AC-SWITCH/cmake/switch.toolchain.cmake + AC-SWITCH/runtime/platform/
# switch/CMakeLists.txt). The only divergence is the link to -ldeko3d:
# v36's renderer backend is gated on ACS_SWITCH_USE_DEKO3D, so we
# follow suit with FH1_SWITCH_HAS_DEKO3D.
#
# Usage:
#   make                 # build via host (assumes devkitPro on PATH)
#   make docker-build    # build inside ac-switch-builder:latest
#   make clean

DEVKITPRO      ?= /opt/devkitpro
DEVKITARM_BIN  := $(DEVKITPRO)/devkitA64/bin

CC      := $(DEVKITARM_BIN)/aarch64-none-elf-g++

LIBNX_INC := $(DEVKITPRO)/libnx/include
LIBNX_LIB := $(DEVKITPRO)/libnx/lib

BUILD  := build
SRC    := source/menu_mock_v36.cpp
TARGET := $(BUILD)/m4-menu-mock-v36.elf
NRO    := $(BUILD)/m4-menu-mock-v36.nro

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
    -ldeko3d \
    -lnx \
    -z nopack-relative-relocs \
    -Wl,--defsym=__nx_heap_size=0x20000000

all: $(NRO)

$(BUILD):
	@mkdir -p $@

$(TARGET): $(SRC) | $(BUILD)
	@echo "  CC  $<"
	$(CC) $(COMMON_CFLAGS) -c $< -o $(BUILD)/menu_mock_v36.o
	@echo "  LD  $@"
	$(CC) $(COMMON_CFLAGS) $(BUILD)/menu_mock_v36.o -o $@ $(LDFLAGS)

$(NRO): $(TARGET) | $(BUILD)
	@echo "  ELF2NRO $@"
	@ELF2NRO=$(DEVKITPRO)/tools/bin/elf2nro; \
	if [ ! -x "$$ELF2NRO" ]; then \
	  echo "elf2nro not at $$ELF2NRO"; exit 2; \
	fi; \
	"$$ELF2NRO" $(TARGET) $(NRO) --nro-name=m4-menu-mock-v36
	@echo "  Built $@"
	@ls -l $(NRO)

clean:
	rm -rf $(BUILD)

docker-build:
	docker run --rm \
	  -v "$(CURDIR)":/project \
	  -w /project \
	  ac-switch-builder:latest \
	  bash -lc 'make clean && make'

.PHONY: all clean docker-build