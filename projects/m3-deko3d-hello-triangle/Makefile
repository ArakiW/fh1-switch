#---------------------------------------------------------------------------------
# m3-deko3d-hello-triangle - M3-D v1 full deko3d pipeline (clear + draw)
#
# Same libnx-app pattern as m3-deko3d-clear-demo. Adds:
#   1. GLSL vertex + fragment shaders compiled to .dksh via UAM offline
#   2. bin2c step converts .dksh to a C array
#   3. Source file loads shaders via dkMemBlockGetCpuAddr + memcpy
#   4. dkCmdBufBindShaders + draw call
#
# Output: m3-deko3d-hello-triangle.nro (~ 260 KB)
#---------------------------------------------------------------------------------

.SUFFIXES:
ifeq ($(strip $(DEVKITPRO)),)
$(error "Please set DEVKITPRO in your environment")
endif

TOPDIR ?= $(CURDIR)
include $(DEVKITPRO)/libnx/switch_rules

#---------------------------------------------------------------------------------
TARGET    := $(notdir $(CURDIR))
BUILD     := build
SOURCES   := source
DATA      := data
INCLUDES  := include
ROMFS     := romfs

ARCH     := -march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -fPIE
CFLAGS   := -g -Wall -O2 -ffunction-sections $(ARCH) $(DEFINES)
CFLAGS   += $(INCLUDE) -D__SWITCH__
CXXFLAGS := $(CFLAGS) -std=gnu++17 -fno-exceptions -fno-rtti
LDFLAGS  := -specs=$(DEVKITPRO)/libnx/switch.specs -g $(ARCH)
LIBS     := -ldeko3dd -lnx

LIBDIRS  := $(PORTLIBS) $(LIBNX)
#---------------------------------------------------------------------------------

ifneq ($(BUILD),$(notdir $(CURDIR)))
#---------------------------------------------------------------------------------
export OUTPUT	:=	$(CURDIR)/$(TARGET)
export TOPDIR	:=	$(CURDIR)

export VPATH	:=	$(foreach dir,$(SOURCES),$(CURDIR)/$(dir)) \
					$(foreach dir,$(DATA),$(CURDIR)/$(dir))

export DEPSDIR	:=	$(CURDIR)/$(BUILD)

CFILES		:=	$(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.c)))
CPPFILES	:=	$(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.cpp)))
SFILES		:=	$(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.s)))
BINFILES	:=	$(foreach dir,$(DATA),$(notdir $(wildcard $(dir)/*.*))) \
				$(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.dksh)))

#---------------------------------------------------------------------------------
ifeq ($(strip $(CPPFILES)),)
	export LD	:=	$(CC)
else
	export LD	:=	$(CXX)
endif
#---------------------------------------------------------------------------------

export OFILES_BIN	:=	$(addsuffix .o,$(BINFILES))
export OFILES_SRC	:=	$(CPPFILES:.cpp=.o) $(CFILES:.c=.o) $(SFILES:.s=.o)
export OFILES 		:=	$(OFILES_BIN) $(OFILES_SRC)
export HFILES_BIN	:=	$(addsuffix .h,$(subst .,_,$(BINFILES)))

export INCLUDE	:=	$(foreach dir,$(INCLUDES),-I$(CURDIR)/$(dir)) \
					$(foreach dir,$(LIBDIRS),-I$(dir)/include) \
					-I$(TOPDIR)/$(BUILD)

export LIBPATHS	:=	$(foreach dir,$(LIBDIRS),-L$(dir)/lib)

.PHONY: all clean

all	:	| $(BUILD)
	@$(MAKE) --no-print-directory -C $(BUILD) -f $(CURDIR)/Makefile

$(BUILD):
	@mkdir -p $@

# Compile GLSL shaders via UAM into .dksh.
# This rule runs at top-make (in TOPDIR, before sub-make).
%.dksh : %.glsl
	@echo "  GLSL->DKSH $(notdir $<)  (via UAM, stage=$*)"
	@case "$*" in \
		*_vsh) stage=vert ;; \
		*_fsh) stage=frag ;; \
		*_tcsh) stage=tess_ctrl ;; \
		*_tesh) stage=tess_eval ;; \
		*_gsh) stage=geom ;; \
		*_comp) stage=comp ;; \
		*) echo "unknown shader stage for $<" >&2; exit 1 ;; \
	esac
	@uam -s $$stage -o $@ $<

clean:
	@rm -fr $(BUILD) $(ROMFS_FOLDERS) $(TARGET).nro $(TARGET).nacp $(TARGET).elf
	@find $(SOURCES) -name '*.dksh' -delete 2>/dev/null || true

#---------------------------------------------------------------------------------
else
.PHONY:	all

DEPENDS	:=	$(OFILES:.o=.d)

all	:	$(OUTPUT).nro

$(OUTPUT).nro	:	$(OUTPUT).elf $(OUTPUT).nacp

$(OUTPUT).elf	:	$(OFILES)

$(OFILES_SRC)	: $(HFILES_BIN)

# bin2c rule: convert .dksh to .o + .h
%.dksh.o %_dksh.h :	%.dksh
	@echo "  bin2c $(notdir $<)"
	@$(bin2o)

-include $(DEPENDS)

endif