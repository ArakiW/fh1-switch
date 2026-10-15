#---------------------------------------------------------------------------------
# m3-c-m3-d-full-demo - end-to-end M3-C → M3-D Switch homebrew
#
# Patterned after m3-deko3d-hello-triangle. Two GLSL shaders are
# compiled to .dksh and baked into the .nro via bin2o:
#   - triangle_vsh.glsl : hand-written vertex shader (4.6 GLSL)
#   - m3c_fragment.glsl : M3-C TranslateToGlsl() output + adapter
# Both are produced by build.sh (which also runs the M3-C translator
# + adapter before invoking make).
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
# .dksh files are produced by UAM in build.sh and live in $(BUILD).
# We list them by name (the build.sh knows which two we need:
# triangle_vsh.dksh + m3c_fragment.dksh).
BINFILES	:=	triangle_vsh.dksh m3c_fragment.dksh
DKSH_DIR	:=	$(BUILD)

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

# copy pre-built .dksh files from build.sh into $(BUILD) at top-make
# so the implicit bin2o rule finds them.
$(BUILD)/%.dksh: ;
	@if [ ! -f $@ ]; then \
	    echo "ERROR: $@ missing -- run build.sh first to compile shaders" >&2; \
	    exit 1; \
	fi

%.dksh : %.glsl
	@echo "  GLSL->DKSH $(notdir $<)"
	@case "$*" in \
		*_vsh) stage=vert ;; \
		*_fsh) stage=frag ;; \
		*_tcsh) stage=tess_ctrl ;; \
		*_tesh) stage=tess_eval ;; \
		*_gsh) stage=geom ;; \
		*_comp) stage=comp ;; \
		*) echo "unknown stage for $<" >&2; exit 1 ;; \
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

%.dksh.o %_dksh.h :	%.dksh
	@echo "  bin2c $(notdir $<)"
	@$(bin2o)

-include $(DEPENDS)

endif