# M2-A/B unit tests for HostPageCache + SlidingWindow (Linux host).
# Reference: docs/research/MEMBASE_SLIDING_WINDOW.md §7.
#
# Pure C++17 Linux build; no Switch toolchain dependency. Run inside the
# existing fh1-rexglue-host docker image (which already has clang 20.1.8).

CXX       ?= clang++
CXXFLAGS  ?= -std=gnu++17 -O2 -g -Wall -Wextra -Wno-unused-parameter
SRCDIR    := source
BUILDDIR  := build

CFILES    := $(wildcard $(SRCDIR)/*.cpp)
OBJS      := $(patsubst $(SRCDIR)/%.cpp,$(BUILDDIR)/%.o,$(CFILES))
BIN       := $(BUILDDIR)/m2-test

.PHONY: all clean test

all: $(BIN)

$(BUILDDIR):
	@mkdir -p $@

$(BUILDDIR)/%.o: $(SRCDIR)/%.cpp | $(BUILDDIR)
	@echo "  CXX   $<"
	@$(CXX) $(CXXFLAGS) -I$(SRCDIR) -c $< -o $@

$(BIN): $(OBJS)
	@echo "  LD    $@"
	@$(CXX) $(CXXFLAGS) -o $@ $(OBJS)

test: $(BIN)
	@./$(BIN)

clean:
	@rm -rf $(BUILDDIR)