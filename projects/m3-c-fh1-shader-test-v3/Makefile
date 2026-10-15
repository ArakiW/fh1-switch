#---------------------------------------------------------------------------------
# m3-c-fh1-shader-test-v3 - M3 真集成 v3
#
# Embeds:
#   - fh1_bentley_paint.vs.dksh  (FH1 real Xenos vertex shader, 768 B, pre-baked)
#   - color_red_fsh.dksh         (hand-written GLSL 4.6 red fragment shader)
#   - color_green_fsh.dksh       (hand-written GLSL 4.6 green fragment shader)
#
# Runtime bindings:
#   - XeSystemConstants UBO at vertex stage, binding id 0
#   - 2 vertex buffers (red triangle top-left, green triangle bottom-right)
#   - 2 draw calls per frame, each with same FH1 VS but different fragment shader
#   - XeSystemConstants.flags cycles 0/1024/256/512 every 60 frames (~1 sec)
#     → exercises 4 Xenos NDC transform paths in Bentley_paint.00.vs_vs_3_0
#
# Output: m3-c-fh1-shader-test-v3.nro (~ 270 KB)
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

# Compile hand-written GLSL fragment shaders via UAM into .dksh.
# (FH1 vert .dksh is pre-baked; only the red + green frag shaders need UAM.)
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
	@find $(SOURCES) -name '*.dksh' -not -name 'fh1_bentley_paint.vs.dksh' -delete 2>/dev/null || true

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