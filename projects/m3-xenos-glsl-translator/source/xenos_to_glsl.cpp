// xenos_to_glsl.cpp - Xenos IR -> GLSL ES 3.10 string
//
// M3-C skeleton translator. Handles the OpCode subset declared in
// `xenos_ir.hpp`. Anything we do not recognise produces a GLSL
// comment so a downstream consumer (uam / glslangValidator) still
// sees a syntactically valid shader.
//
// Control flow: kIf / kElse / kEndIf form a balanced block structure.
// kCmp populates a vec4 mask that kIf then tests via `r[c].x > 0.5`.

#include "xenos_to_glsl.hpp"

#include <array>
#include <iomanip>
#include <sstream>
#include <string>
#include <vector>

namespace fh1::m3 {

namespace {

const char* kRegName(uint8_t r) {
    // Virtual registers are emitted as `r[N]` array references. The
    // array is declared above as `vec4 r[256]`. We use `[N]` rather
    // than zero-padded `rNNN` identifiers because some GLSL ES 3.10
    // parsers (glslangValidator 12.x strict mode) refuse to tokenise
    // identifiers that look like "r009" as a single token.
    static thread_local std::array<char, 8> buf;
    std::snprintf(buf.data(), buf.size(), "r[%u]", r);
    return buf.data();
}

const char* kSamplerName(size_t s) {
    static thread_local std::array<char, 16> buf;
    std::snprintf(buf.data(), buf.size(), "smp%03zu", s);
    return buf.data();
}

// Emit a single body instruction (assumes we are inside the correct
// branch context). kIf / kElse / kEndIf / kBranch are NOT body
// instructions -- they are handled separately by TranslateToGlsl.
std::string EmitBodyInstruction(const IrInstruction& ins) {
    std::ostringstream os;
    switch (ins.op) {
        case OpCode::kAdd:
            os << "  " << kRegName(ins.c) << " = " << kRegName(ins.a)
               << " + " << kRegName(ins.b) << ";\n";
            break;
        case OpCode::kMul:
            os << "  " << kRegName(ins.c) << " = " << kRegName(ins.a)
               << " * " << kRegName(ins.b) << ";\n";
            break;
        case OpCode::kMad:
            // a*b + c. We expand the multiply+add inline rather than
            // calling GLSL ES 3.10's `mad` (which glslang 12.x's
            // strict mode rejects for vec4) or `fma` (which is only
            // available under the GL_OES_gpu_shader5 extension and
            // we don't want to require an extension for v0).
            os << "  " << kRegName(ins.c) << " = " << kRegName(ins.a)
               << " * " << kRegName(ins.b) << " + " << kRegName(0xff)
               << ";\n";
            break;
        case OpCode::kFma:
            // Same expansion as Mad -- avoiding fma() to dodge the
            // OES_gpu_shader5 extension requirement.
            os << "  " << kRegName(ins.c) << " = " << kRegName(ins.a)
               << " * " << kRegName(ins.b) << " + " << kRegName(0xfe)
               << ";\n";
            break;
        case OpCode::kMov:
            os << "  " << kRegName(ins.c) << " = " << kRegName(ins.a)
               << ";\n";
            break;
        case OpCode::kSample:
            // sampler index derived from the b operand: a=sampler_idx
            // (0..15), b=uv_register. The host keeps an ordered list of
            // samplers; the M3 test fixtures declare them explicitly.
            os << "  " << kRegName(ins.c) << " = texture("
               << kSamplerName(ins.a)
               << ", " << kRegName(ins.b) << ".xy);\n";
            break;
        case OpCode::kExport:
            os << "  // export: " << kRegName(ins.c)
               << " (handled by M5+, not emitted here)\n";
            break;
        case OpCode::kCmp:
            // r[c] = vec4(r[a].x > r[b].x ? 1.0 : 0.0). Other lanes
            // of r[c] zeroed out so a later `if (r[c].x > 0.5)` is
            // unambiguous.
            os << "  " << kRegName(ins.c) << " = vec4(("
               << kRegName(ins.a) << ".x > " << kRegName(ins.b)
               << ".x) ? 1.0 : 0.0, 0.0, 0.0, 0.0);\n";
            break;
        case OpCode::kBranch:
            // Unconditional branch marker. In a flat IR with
            // structured kIf/kElse/kEndIf blocks, the translator
            // ignores kBranch (it implies the next kEndIf). For now
            // emit a comment so the IR is still inspectable.
            os << "  // M3-C kBranch (marker; structured kIf handles flow)\n";
            break;
        case OpCode::kIf:
        case OpCode::kElse:
        case OpCode::kEndIf:
            // Handled by the outer loop; never reach here.
            os << "  // M3-C internal: " << static_cast<int>(ins.op) << "\n";
            break;
        case OpCode::kUnknown:
        default:
            os << "  // M3-C unknown opcode (a=" << static_cast<int>(ins.a)
               << ", b=" << static_cast<int>(ins.b) << ")\n";
            break;
    }
    return os.str();
}

// Branch-context stack frame. Tracks whether we are currently
// inside an "if" branch (skip the else), an "else" branch, or
// outside any branch (emit normally).
struct BranchCtx {
    bool   in_if_branch  = true;   // true until we see kElse
    bool   in_else_branch = false;
    bool   active         = true;   // if false, suppress output
};

}  // namespace

std::string TranslateToGlsl(const IrProgram& prog) {
    std::ostringstream os;
    // GLSL ES 3.10 fragment shader prologue: version directive,
    // default precision qualifiers (required for `float` in fragment
    // shaders, glslangValidator strict mode rejects otherwise), and
    // the fragment output. The Switch deko3d runtime expects a
    // single 4-component colour output at location 0.
    os << "#version 310 es\n";
    os << "precision highp float;\n";
    os << "precision highp int;\n";
    os << "\n";
    os << "// Generated by FH1-Switch Xenos->GLSL translator (M3-C skeleton)\n";
    os << "// Translates only the OpCode subset declared in xenos_ir.hpp.\n\n";

    // Declare sampler uniforms (smp000, smp001, ...). Each binding is
    // sequential; the Switch / deko3d runtime maps these to texture
    // units in the same order.
    for (size_t i = 0; i < prog.samplers.size(); ++i) {
        os << "uniform sampler2D " << kSamplerName(i) << ";\n";
    }
    if (!prog.samplers.empty()) os << "\n";

    // Declare output for fragment shader.
    os << "layout(location = 0) out vec4 FH1_OUT_COLOR;\n\n";

    // Declare the 256 Xenos vec4 register file as a single array
    // (avoids any GLSL parser quirks around zero-padded numeric
    // identifiers like `r009`).
    os << "vec4 r[256];\n\n";

    os << "void main() {\n";
    // If the IR is empty, we still produce a valid noop main.
    if (prog.instructions.empty()) {
        os << "  FH1_OUT_COLOR = vec4(0.0);\n";
        os << "}\n";
        return os.str();
    }

    // Walk instructions, emitting body / branch markers. The branch
    // stack tracks the if/else/end-if nesting. Each new kIf pushes
    // a new BranchCtx; kElse flips it; kEndIf pops it.
    std::vector<BranchCtx> stack;
    stack.push_back({true, false, true});  // top-level is always active

    for (size_t i = 0; i < prog.instructions.size(); ++i) {
        const auto& ins = prog.instructions[i];
        BranchCtx& top = stack.back();
        if (!top.active) {
            // Skip body. But we still need to track the if/else/end-if
            // structure so the stack stays balanced.
            if (ins.op == OpCode::kIf) {
                BranchCtx dead = {true, false, false};
                stack.push_back(dead);
            } else if (ins.op == OpCode::kElse) {
                if (stack.size() > 1) {
                    auto& inner = stack[stack.size() - 2];
                    inner.in_if_branch = false;
                    inner.in_else_branch = true;
                    inner.active = true;  // else branch is now active
                }
            } else if (ins.op == OpCode::kEndIf) {
                if (stack.size() > 1) {
                    stack.pop_back();
                }
            }
            continue;
        }
        if (ins.op == OpCode::kIf) {
            // r[c].x > 0.5 is the test. kIf c is the condition register
            // populated by a preceding kCmp.
            os << "  if (" << kRegName(ins.c) << ".x > 0.5) {\n";
            stack.push_back({true, false, true});
        } else if (ins.op == OpCode::kElse) {
            os << "  } else {\n";
            // Flip the *parent* frame: we are now in the else branch.
            // The new top-of-stack reflects this.
            if (stack.size() > 1) {
                stack.pop_back();
                stack.push_back({false, true, true});
            }
        } else if (ins.op == OpCode::kEndIf) {
            os << "  }\n";
            if (stack.size() > 1) {
                stack.pop_back();
            }
        } else {
            os << EmitBodyInstruction(ins);
        }
    }

    // Sanity: stack should be back to {active=true} at the end.
    // If the IR had unbalanced kIf/kEndIf, we leave a comment.
    if (stack.size() != 1) {
        os << "  // M3-C WARNING: unbalanced kIf/kEndIf (stack size "
           << stack.size() << ")\n";
    }

    // Final so the shader at least writes to its declared output.
    os << "  FH1_OUT_COLOR = vec4(0.0, 0.0, 0.0, 1.0);\n";
    os << "}\n";
    return os.str();
}

}  // namespace fh1::m3