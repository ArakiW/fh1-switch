// xenos_ir.hpp - intermediate representation for the Xenos→GLSL translator
//
// M3-C skeleton. This is NOT a full Xenos shader decoder — it is a
// purpose-built IR for the limited subset that FH1's vertex / pixel
// shaders actually need (per `docs/research/DEKO3D_BACKEND_DESIGN.md`
// §5 "Xenos register bytecode → GLSL"). The full Xenos ucode format
// is implemented by upstream ReXGlue (see
// `src/graphics/pipeline/shader/ucode.cpp`); this header exists so
// the M3-C test fixtures can construct IR trees without depending
// on the host C++ ABI of that module.

#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace fh1::m3 {

// 4-component float register (GLSL "vec4" equivalent).
struct Vec4 {
    float x = 0.0f, y = 0.0f, z = 0.0f, w = 0.0f;
};

enum class OpCode : uint8_t {
    kAdd    = 0,    // a + b
    kMul    = 1,    // a * b
    kMad    = 2,    // a * b + c
    kFma    = 3,    // fused mul-add (precision hint for Switch GPU)
    kMov    = 4,    // copy
    kSample = 16,   // texture2D(sampler, uv)
    kExport = 32,   // pixel shader export
    kCmp    = 64,   // r[c] = vec4(r[a].x > r[b].x ? 1.0 : 0.0) -- compare mask
    kIf     = 65,   // if (r[c].x > 0.5) { ... } -- branch begin
    kElse   = 66,   // else { ... } -- branch alternate
    kEndIf  = 67,   // } -- branch end
    kBranch = 68,   // unconditional -- (translator handles as a no-op marker)
    kUnknown = 255  // opcode not yet handled by the translator
};

// ALU-style 3-operand instruction. c is the destination; a and b
// are sources (constant 0..255 for `lit`, register id for `reg`).
struct IrInstruction {
    OpCode  op    = OpCode::kUnknown;
    uint8_t c     = 0;     // destination register id (or branch target for kIf)
    uint8_t a     = 0;     // source A (for kCmp)
    uint8_t b     = 0;     // source B (for kCmp)
};

// Pixel / vertex shader program: a linear stream of instructions.
struct IrProgram {
    std::vector<IrInstruction> instructions;
    // Texture samplers referenced by sample instructions.
    std::vector<std::string> samplers;
};

// A single source operand either references a virtual register
// (0..255) or a literal constant (0..255 stored in `c`).
struct Operand {
    bool        is_literal = false;
    uint8_t     c          = 0;     // literal value (if is_literal)
    uint8_t     reg        = 0;     // virtual register (otherwise)
};

}  // namespace fh1::m3