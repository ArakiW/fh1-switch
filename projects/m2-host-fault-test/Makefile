# m2-host-fault-test - host-side proof of the membase sliding-window
# design. Linux x86_64 only.

CXX       ?= clang++
CXXFLAGS  ?= -std=gnu++17 -O2 -g -Wall -Wextra -Wno-unused-parameter

SRCDIR    := source
BUILDDIR  := build

CFILES    := $(wildcard $(SRCDIR)/*.cpp)
OBJS      := $(patsubst $(SRCDIR)/%.cpp,$(BUILDDIR)/%.o,$(CFILES))
BIN       := $(BUILDDIR)/m2-fault-test

.PHONY: all clean test

all: $(BIN)

$(BUILDDIR):
	@mkdir -p $@

$(BUILDDIR)/%.o: $(SRCDIR)/%.cpp | $(BUILDDIR)
	@echo "  CXX   $<"
	@$(CXX) $(CXXFLAGS) -c $< -o $@

$(BIN): $(OBJS)
	@echo "  LD    $@"
	@$(CXX) $(CXXFLAGS) -o $@ $(OBJS)

test: $(BIN)
	@./$(BIN)

clean:
	@rm -rf $(BUILDDIR)