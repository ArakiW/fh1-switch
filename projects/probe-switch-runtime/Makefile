#---------------------------------------------------------------------------------
# probe-switch-runtime - Switch host runtime probe (M1-E)
#
# Same skeleton as skeleton-nro/Makefile, plus -pthread for std::thread and
# libatomic for std::atomic on aarch64-none-elf-gcc. devkitPro's libc is
# newlib (pthread-posix wrapper around the kernel thread svc), which is
# exactly the layer we need to verify before trusting ReXGlue's
# src/core/threading_posix.cpp on Switch.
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
LD          :=  $(CXX)
AR          :=  $(DEVKITPRO)/devkitA64/bin/aarch64-none-elf-ar
OBJCOPY    :=  $(DEVKITPRO)/devkitA64/bin/aarch64-none-elf-objcopy

INCLUDES   :=  $(foreach dir,$(INCLUDES),-I$(TOPDIR)/$(dir)) \
               $(foreach dir,$(LIBDIRS),-I$(dir)/include)
LIBPATHS   :=  $(foreach dir,$(LIBDIRS),-L$(dir)/lib)

CFLAGS     +=  $(INCLUDES)
CXXFLAGS   +=  $(INCLUDES)
LDFLAGS    +=  $(LIBPATHS)

CFILES     :=  $(wildcard $(SOURCES)/*.c)
CPPFILES   :=  $(wildcard $(SOURCES)/*.cpp)
SFILES     :=  $(wildcard $(SOURCES)/*.s)
OBJS       :=  $(patsubst $(SOURCES)/%.c,$(BUILD)/%.o,$(CFILES)) \
               $(patsubst $(SOURCES)/%.cpp,$(BUILD)/%.o,$(CPPFILES)) \
               $(patsubst $(SOURCES)/%.s,$(BUILD)/%.o,$(SFILES))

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

$(TOPDIR)/$(TARGET).elf: $(OBJS)
	@echo "  LD    $@"
	@$(LD) $(LDFLAGS) -o $@ $(OBJS) $(LIBS) -pthread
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