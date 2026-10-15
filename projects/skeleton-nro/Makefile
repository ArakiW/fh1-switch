#---------------------------------------------------------------------------------
# skeleton-nro - minimal Switch homebrew (M1-C probe)
#
# Simplified single-pass Makefile (no recursive make). Output layout:
#   build/main.o        -- compiled object
#   build/main.elf      -- linked ELF
#   skeleton-nro.nro    -- elf2nro wrapper for hbmenu
#
# devkitPro conventions are used (switch_rules provides %.nro, %.elf rules),
# but we avoid the recursive-make dance by doing the compile in-line here.
#---------------------------------------------------------------------------------

ifeq ($(strip $(DEVKITPRO)),)
$(error "Please set DEVKITPRO in your environment. export DEVKITPRO=<path to>/devkitpro")
endif

TOPDIR := $(CURDIR)
include $(DEVKITPRO)/libnx/switch_rules

#---------------------------------------------------------------------------------
TARGET      :=  $(notdir $(TOPDIR))
BUILD       :=  build
SOURCES     :=  source
DATA        :=  data
INCLUDES    :=  include

ARCH        :=  -march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -fPIE

CFLAGS      :=  -g -Wall -O2 -ffunction-sections $(ARCH) $(DEFINES) $(INCLUDE) -D__SWITCH__
CXXFLAGS    :=  $(CFLAGS) -std=gnu++17 -fno-exceptions -fno-rtti
ASFLAGS     :=  -g $(ARCH)
LDFLAGS     :=  -specs=$(DEVKITPRO)/libnx/switch.specs -g $(ARCH) -Wl,-Map,$(TOPDIR)/build/$(TARGET).map
LIBS        :=  -ldeko3d -lnx -lm
LIBDIRS     :=  $(PORTLIBS) $(LIBNX)
#---------------------------------------------------------------------------------

CC          :=  $(DEVKITPRO)/devkitA64/bin/aarch64-none-elf-gcc
CXX         :=  $(DEVKITPRO)/devkitA64/bin/aarch64-none-elf-g++
LD          :=  $(CXX)   # we compile main.cpp (uses deko3d.hpp), so use C++ for the link step too
AR          :=  $(DEVKITPRO)/devkitA64/bin/aarch64-none-elf-ar
OBJCOPY    :=  $(DEVKITPRO)/devkitA64/bin/aarch64-none-elf-objcopy

INCLUDES   :=  $(foreach dir,$(INCLUDES),-I$(TOPDIR)/$(dir)) \
               $(foreach dir,$(LIBDIRS),-I$(dir)/include)
LIBPATHS   :=  $(foreach dir,$(LIBDIRS),-L$(dir)/lib)

CFLAGS     +=  $(INCLUDES)
CXXFLAGS   +=  $(INCLUDES)
LDFLAGS    +=  $(LIBPATHS)

# Source enumeration
CFILES     :=  $(wildcard $(SOURCES)/*.c)
CPPFILES   :=  $(wildcard $(SOURCES)/*.cpp)
SFILES     :=  $(wildcard $(SOURCES)/*.s)
OBJS       :=  $(patsubst $(SOURCES)/%.c,$(BUILD)/%.o,$(CFILES)) \
               $(patsubst $(SOURCES)/%.cpp,$(BUILD)/%.o,$(CPPFILES)) \
               $(patsubst $(SOURCES)/%.s,$(BUILD)/%.o,$(SFILES))

#---------------------------------------------------------------------------------
.PHONY: all clean

all: $(BUILD) $(TOPDIR)/$(TARGET).nro

$(BUILD):
	@mkdir -p $@

$(BUILD)/%.o: $(SOURCES)/%.c | $(BUILD)
	@echo "  CC    $<"
	@$(CC) -MMD -MP -MF $(BUILD)/$*.d $(CFLAGS) -c $< -o $@

$(BUILD)/%.o: $(SOURCES)/%.cpp | $(BUILD)
	@echo "  CXX   $<"
	@$(CXX) -MMD -MP -MF $(BUILD)/$*.d $(CXXFLAGS) -c $< -o $@

$(BUILD)/%.o: $(SOURCES)/%.s | $(BUILD)
	@echo "  AS    $<"
	@$(CC) -c $(ASFLAGS) $< -o $@

# Inlined %.elf + %.nro rules (we skip the recursive-make dance and just
# link in this Makefile, then elf2nro produces the .nro).
$(TOPDIR)/$(TARGET).elf: $(OBJS)
	@echo "  LD    $@"
	@$(LD) $(LDFLAGS) -o $@ $(OBJS) $(LIBS)
	@$(DEVKITPRO)/devkitA64/bin/aarch64-none-elf-nm -CSn $@ > $(BUILD)/$(TARGET).lst

$(TOPDIR)/$(TARGET).nro: $(TOPDIR)/$(TARGET).elf $(TOPDIR)/$(TARGET).nacp
	@echo "  NRO   $@"
	@$(DEVKITPRO)/tools/bin/elf2nro $< $@ $(NROFLAGS)
	@echo "built ... $(notdir $@)"

$(TOPDIR)/$(TARGET).nacp:
	@$(DEVKITPRO)/tools/bin/nacptool --create "$(TARGET)" "FH1-Switch" "0.1.0" $@ $(NACPFLAGS)
	@echo "built ... $(notdir $@)"

clean:
	@echo "clean ..."
	@rm -fr $(BUILD) $(TOPDIR)/$(TARGET).nro $(TOPDIR)/$(TARGET).nacp $(TOPDIR)/$(TARGET).elf

-include $(OBJS:.o=.d)