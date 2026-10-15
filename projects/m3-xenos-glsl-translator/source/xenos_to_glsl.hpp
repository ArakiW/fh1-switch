// xenos_to_glsl.hpp - Xenos IR -> GLSL ES 3.10 string
//
// M3-C skeleton translator. The full set of Xenos instructions is
// much larger; this file handles a strict subset sufficient for the
// M3 unit tests. Unknown opcodes emit a GLSL comment so a human can
// see what was not translated, and the surrounding program still
// produces valid GLSL ES 3.10 source.

#pragma once

#include <string>

#include "xenos_ir.hpp"

namespace fh1::m3 {

// Translate an IrProgram to a GLSL ES 3.10 fragment-shader-style
// string. The output is valid GLSL ES 3.10 (no extensions needed
// beyond those on Switch). It can be fed to uam to produce a .dksh.
//
// The "main" function emits each translated instruction as a
// sequence of GLSL statements, then a noop `gl_Position = vec4(0);`
// so the output is at least syntactically a valid shader. The actual
// FH1 shaders will use real exports; that is M5 work.
std::string TranslateToGlsl(const IrProgram& prog);

}  // namespace fh1::m3