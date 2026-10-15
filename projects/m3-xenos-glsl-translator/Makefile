# m3-xenos-glsl-translator - host-side Xenos->GLSL ES 3.10 translator
# skeleton. Pure C++17, runs anywhere we have clang.
#
# ReXGlue upstream has `src/graphics/pipeline/shader/spirv_translator.cpp`
# for the SPIR-V path; this project re-implements a *narrow* GLSL
# ES path on top of the v0 IR subset defined in source/xenos_ir.hpp.
# See `docs/research/DEKO3D_BACKEND_DESIGN.md` §5 for context.

CXX       ?= clang++
CXXFLAGS  ?= -std=gnu++17 -O2 -g -Wall -Wextra -Wno-unused-parameter

SRCDIR    := source
TESTDIR   := tests
BUILDDIR  := build

OBJS      := $(BUILDDIR)/xenos_to_glsl.o
TESTOBJS  := $(BUILDDIR)/main.o

BIN       := $(BUILDDIR)/m3-translator-test

.PHONY: all clean test

all: $(BIN)

$(BUILDDIR):
	@mkdir -p $@

$(BUILDDIR)/%.o: $(SRCDIR)/%.cpp | $(BUILDDIR)
	@echo "  CXX   $<"
	@$(CXX) $(CXXFLAGS) -I$(SRCDIR) -c $< -o $@

$(BUILDDIR)/%.o: $(TESTDIR)/%.cpp | $(BUILDDIR)
	@echo "  CXX   $<"
	@$(CXX) $(CXXFLAGS) -I$(SRCDIR) -c $< -o $@

$(BIN): $(OBJS) $(TESTOBJS)
	@echo "  LD    $@"
	@$(CXX) $(CXXFLAGS) -o $@ $(OBJS) $(TESTOBJS)

test: $(BIN)
	@./$(BIN)

clean:
	@rm -rf $(BUILDDIR)