#---------------------------------------------------------------------------------
# m3-deko3d-backend-skeleton -- M3-B deliverable for FH1 Switch port.
#
# Outputs (all from the same source tree):
#   1. m3-deko3d-backend-skeleton.elf
#      Standalone .nro boot target. Runs on Eden / sx / real Switch,
#      opens a deko3d device via the SwitchGraphicsSystem class,
#      clears the screen and draws a triangle, then idles in
#      appletMainLoop until + is pressed.
#
#   2. libdeko3d_backend.a
#      Static library that contains ONLY the IGraphicsSystem-shaped
#      surface (deko3d_init + deko3d_graphics_system). Future
#      runtime link step will pull this .a into librexglue.a
#      archive (or link alongside it via --start-group).
#
# Both outputs are produced from the same set of .cpp files; the
# standalone .nro adds main.cpp + linked libnx.
#
# deko3d is from portlibs/switch; libnx is the standard devkitPro
# homebrew runtime. UAM (uam tool) compiles GLSL ES 3.10 / GLSL 4.6
# source files into .dksh; we then bin2o them into the .nro.
#---------------------------------------------------------------------------------

.SUFFIXES:
ifeq ($(strip $(DEVKITPRO)),)
$(error "Please set DEVKITPRO in your environment. export DEVKITPRO=<path to>/devkitpro")
endif

TOPDIR := $(CURDIR)
include $(DEVKITPRO)/libnx/switch_rules

#---------------------------------------------------------------------------------
TARGET    := $(notdir $(CURDIR))
BUILD     := build
SOURCES   := source

ARCH      := -march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -fPIE
# NOTE: use `=` so $(INCLUDE) is expanded lazily -- switch_rules
# defines INCLUDE via an `export :=` later in this file. With `:=`
# the CFLAGS definition would capture an empty $(INCLUDE).
CFLAGS    = -g -Wall -O2 -ffunction-sections $(ARCH) $(DEFINES) $(INCLUDE) $(SDK_INCLUDE) -D__SWITCH__ -DSPDLOG_NO_TZ_OFFSET -DREXGLUE_BUILD_CONFIG=\"Release\"
# NOTE: gnu++23, not gnu++17.  rex/types.h declares
#   `using be = endian_store<T, std::endian::big>;`
# and std::endian is C++20.  Under gnu++17 that line dies as
# "'be' does not name a type", which then cascades into every
# static_assert_size() in rex/system/xtypes.h (X_SLIST_HEADER, X_KSPINLOCK, ...)
# reporting bogus size mismatches.  gnu++23 also matches how the NRO's main
# translation unit is compiled, so the two agree on layout.
#
# -fno-exceptions / -fno-rtti are deliberately NOT set: this archive is linked
# into a NRO built with plain gnu++23, and the SDK headers rely on ordinary
# C++ semantics.
CXXFLAGS  = $(CFLAGS) -std=gnu++23
LDFLAGS   = -specs=$(DEVKITPRO)/libnx/switch.specs -g $(ARCH)
LIBS      = -ldeko3dd -lnx

LIBDIRS   = $(PORTLIBS) $(LIBNX)

# The rexglue SDK headers.  deko3d_graphics_system.{h,cpp} derive from the real
# rex::system::IGraphicsSystem instead of a hand-rolled vtable, so they need
# <rex/...> on the include path.
#
# These must NOT go through INCLUDES: line 99 turns every entry of INCLUDES
# into -I$(CURDIR)/<entry>, which mangles an absolute path.
#
# /work/sdk is a decoy -- E:\AI\FH1_SWITCH\sdk is an EMPTY directory, so
# pointing at it fails with "rex/system/interfaces/graphics.h: No such file".
REXGLUE_SDK := /work/.local/pinyon-shift/.local/rexglue
SDK_INCLUDE := -I$(REXGLUE_SDK)/include \
               -I$(REXGLUE_SDK)/include/rex/platform/switch_posix \
               -I$(REXGLUE_SDK)/src \
               -I$(REXGLUE_SDK)/thirdparty
#---------------------------------------------------------------------------------

# Static-library target -- excludes main.cpp (which has the libnx
# console+applet loop). Everything else (deko3d_init, deko3d_graphics_system,
# the C-ABI factory) goes into this archive.
LIBNAME   := libdeko3d_backend
LIB_SRC   := $(filter-out $(SOURCES)/main.cpp, $(wildcard $(SOURCES)/*.cpp))
LIB_OBJ   := $(patsubst $(SOURCES)/%.cpp,$(BUILD)/lib/%.o,$(LIB_SRC))

# Standalone .nro sources.
NRO_SRC    := $(wildcard $(SOURCES)/*.cpp)
NRO_OBJ    := $(patsubst $(SOURCES)/%.cpp,$(BUILD)/%.o,$(NRO_SRC))

# Shaders (built only when uam is on PATH).
SHADER_VSH := $(SOURCES)/triangle_vsh.glsl
SHADER_FSH := $(SOURCES)/color_fsh.glsl
DKSH_VSH   := $(SOURCES)/triangle_vsh.dksh
DKSH_FSH   := $(SOURCES)/color_fsh.dksh

#---------------------------------------------------------------------------------
ifneq ($(BUILD),$(notdir $(CURDIR)))
#---------------------------------------------------------------------------------
export OUTPUT   := $(CURDIR)/$(TARGET)
export TOPDIR   := $(CURDIR)

export VPATH    := $(foreach dir,$(SOURCES),$(CURDIR)/$(dir))

export DEPSDIR  := $(CURDIR)/$(BUILD)

CFILES    := $(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.c)))
CPPFILES  := $(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.cpp)))
SFILES    := $(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.s)))
# Bin list intentionally empty here: bin2o produces non-PIC .o files
# which can't be linked into a -fPIE NRO. We compile the .glsl to
# .dksh via uam (in build.sh) but don't bin2o them into the .nro;
# the .nro loads .dksh from sdmc:/switch/fh1/shaders/ at runtime.
BINFILES  :=

#---------------------------------------------------------------------------------
ifeq ($(strip $(CPPFILES)),)
	export LD := $(CC)
else
	export LD := $(CXX)
endif
#---------------------------------------------------------------------------------

export OFILES_BIN    := $(addsuffix .o,$(BINFILES))
export OFILES_SRC    := $(CPPFILES:.cpp=.o) $(CFILES:.c=.o) $(SFILES:.s=.o)
export OFILES        := $(OFILES_BIN) $(OFILES_SRC)
export HFILES_BIN    := $(addsuffix .h,$(subst .,_,$(BINFILES)))

export INCLUDE := $(foreach dir,$(INCLUDES),-I$(CURDIR)/$(dir)) \
                  $(foreach dir,$(LIBDIRS),-I$(dir)/include) \
                  -I$(TOPDIR)/$(BUILD)

export LIBPATHS := $(foreach dir,$(LIBDIRS),-L$(dir)/lib)

.PHONY: all clean lib shaders

all : lib $(SHADER_DKSH) | $(BUILD)
	@$(MAKE) --no-print-directory -C $(BUILD) -f $(CURDIR)/Makefile

shaders : $(SHADER_DKSH)

lib : $(BUILD)/$(LIBNAME).a

$(BUILD):
	@mkdir -p $@

# Compile GLSL shaders via UAM (host must have uam on PATH).
SHADER_DKSH := $(SOURCES)/triangle_vsh.dksh $(SOURCES)/color_fsh.dksh

$(SOURCES)/triangle_vsh.dksh : $(SOURCES)/triangle_vsh.glsl
	@echo "  GLSL->DKSH triangle_vsh.dksh"
	@uam -s vert -o $@ $<

$(SOURCES)/color_fsh.dksh : $(SOURCES)/color_fsh.glsl
	@echo "  GLSL->DKSH color_fsh.dksh"
	@uam -s frag -o $@ $<

# Static library target.
$(BUILD)/$(LIBNAME).a : $(LIB_OBJ)
	@echo "  AR    $@"
	@mkdir -p $(BUILD)
	@$(AR) rcs $@ $^

$(BUILD)/lib/%.o : $(SOURCES)/%.cpp | $(BUILD)
	@mkdir -p $(BUILD)/lib
	@echo "  CXX   $< (lib)"
	@$(CXX) $(CXXFLAGS) -c $< -o $@

# GLSL -> DKSH (used by both branches). uam must be on PATH.
%.dksh : %.glsl
	@echo "  GLSL->DKSH $(notdir $<)"
	@case "$*" in \
		*_vsh) stage=vert ;; \
		*_fsh) stage=frag ;; \
		*_tcsh) stage=tess_ctrl ;; \
		*_tesh) stage=tess_eval ;; \
		*_gsh) stage=geom ;; \
		*_comp) stage=comp ;; \
		*) stage=frag ;; \
	esac; \
	uam -s $$stage -o $@ $<

clean:
	@echo "clean ..."
	@rm -fr $(BUILD) $(ROMFS_FOLDERS) $(TARGET).nro $(TARGET).nacp $(TARGET).elf \
	         $(TARGET).nso $(LIBNAME).a \
	         $(SOURCES)/*.dksh $(SOURCES)/*_dksh.h
	@find $(SOURCES) -name '*.dksh' -delete 2>/dev/null || true

#---------------------------------------------------------------------------------
else
.PHONY: all

DEPENDS	:= $(OFILES:.o=.d)

all	:	$(OUTPUT).nro

$(OUTPUT).nro	:	$(OUTPUT).elf $(OUTPUT).nacp

$(OUTPUT).elf	:	$(OFILES)

$(OFILES_SRC)	: $(HFILES_BIN)

# bin2c rule: convert .dksh to .o + .h.
%.dksh.o %_dksh.h :	%.dksh
	@echo "  bin2o $(notdir $<)"
	@$(bin2o)

-include $(DEPENDS)
endif