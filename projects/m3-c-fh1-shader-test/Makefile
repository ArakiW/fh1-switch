#---------------------------------------------------------------------------------
# m3-c-fh1-shader-test - M3-C Sub-task C
#
# Embeds two real FH1 (Forza Horizon 1 / Xbox 360) .dksh shaders produced by
# the M3-C Sub-task A+B pipeline (Xenos ucode -> SPIR-V 1.5 -> GLSL ES 3.10
# -> .dksh) into a Switch homebrew nro that boots, initializes deko3d, binds
# the FH1 vert+frag shaders, and renders a triangle.
#
# We do NOT bind XeSystemConstants / XeBoolLoopConstants / XeFetchConstants
# UBOs or the XeSharedMemory SSBO. The visual output is therefore
# uninitialized (the FH1 vertex shader references uniforms at offset 0 etc.
# and may produce NaN positions); what matters for this test is that
# deko3d accepts the .dksh binaries and the pipeline construction doesn't
# error out.
#
# Output: m3-c-fh1-shader-test.nro (~ 256 KB expected)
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
LDFLAGS  := -specs=$(DEVKITPRO)/libnx/switch.specs -g $(ARCH) ${LDFLAGS_EXTRA}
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

clean:
	@rm -fr $(BUILD) $(ROMFS_FOLDERS) $(TARGET).nro $(TARGET).nacp $(TARGET).elf

#---------------------------------------------------------------------------------
else
.PHONY:	all

DEPENDS	:=	$(OFILES:.o=.d)

all	:	$(OUTPUT).nro

$(OUTPUT).nro	:	$(OUTPUT).elf $(OUTPUT).nacp

$(OUTPUT).elf	:	$(OFILES)

# Each shader .dksh generates a .o and a _dksh.h. The .cpp depends on
# both headers, so make must invoke bin2o before trying to compile the
# cpp. We model this as: source object files list each shader's .h as a
# direct dependency (also see source/fh1_shader_test.cpp).
$(OFILES_SRC)	: $(HFILES_BIN)

fh1_shader_test.o : fh1_bentley_paint.vs_dksh.h fh1_drop_shadow_03.ps_dksh.h

# bin2o rule: convert .dksh to .o + .h
%.dksh.o %_dksh.h :	%.dksh
	@echo "  bin2c $(notdir $<)"
	@$(bin2o)

-include $(DEPENDS)

endif