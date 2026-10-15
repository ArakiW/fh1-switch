// adapter.cpp - M3-C (Xenos IR -> GLSL ES 3.10) + adapter to GLSL 4.6
//
// M3-C produces GLSL ES 3.10 fragment shader syntax:
//   #version 310 es
//   precision highp float;
//   precision highp int;
//   layout(location = 0) out vec4 FH1_OUT_COLOR;
//   uniform sampler2D smp000;
//   vec4 r[256];
//   void main() { ... texture(smpXXX, r[N].xy); ... }
//
// deko3d expects GLSL 4.6 fragment shader syntax:
//   #version 460
//   layout(location = 0) out vec4 outColor;
//   uniform sampler2D smpXXX;
//   vec4 r[256];
//   void main() { ... }
//
// This program (a) builds a Xenos IR fragment program that exercises
// sampler + arithmetic + mov + sample, (b) calls M3-C's TranslateToGlsl
// to get the GLSL ES 3.10 output, (c) rewrites the syntax to GLSL 4.6
// fragment shader form (drop `precision`, change output name), and
// (d) writes the result to source/m3c_fragment.glsl. The build.sh then
// runs uam to compile that GLSL into a .dksh and links it into a
// homebrew .nro that draws a textured triangle using M3-C's GLSL output.

#include <cstdint>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>

#include "../xenos_ir.hpp"
#include "../xenos_to_glsl.hpp"

using namespace fh1::m3;

static std::string AdaptGlsl310To460Fragment(const std::string& glsl310) {
    // Strategy: line-based rewrite. GLSL ES 3.10 -> GLSL 4.6 fragment
    // shader changes are:
    //   - #version 310 es -> #version 460
    //   - remove "precision highp X;" lines (desktop GL defaults to highp)
    //   - rename FH1_OUT_COLOR -> outColor (matches devkitPro convention)
    //   - keep everything else (texture(), smpXXX, r[N], layout, etc.)
    std::istringstream in(glsl310);
    std::ostringstream out;
    std::string line;
    while (std::getline(in, line)) {
        if (line.rfind("#version", 0) == 0) {
            out << "#version 460\n";
            continue;
        }
        if (line.rfind("precision highp", 0) == 0) {
            continue;
        }
        // Replace output name.
        auto pos = line.find("FH1_OUT_COLOR");
        while (pos != std::string::npos) {
            line.replace(pos, std::string("FH1_OUT_COLOR").size(), "outColor");
            pos = line.find("FH1_OUT_COLOR", pos + 8);
        }
        out << line << "\n";
    }
    return out.str();
}

int main() {
    // Build a Xenos IR fragment program that does:
    //   r[0]  = (1, 1, 1, 1)          ; hard-coded "white" via mov chain
    //   r[2]  = texture(smp000, r[4].xy) ; sample from sampler 0
    //   r[5]  = r[2] + r[0]           ; add sampled color and white
    //   output: r[5]
    IrProgram prog;
    prog.samplers.push_back("diffuse");
    // mov chain:  r[0] = r[1]; (host binds r[1] to a constant if needed;
    // for the demo, the translator will emit the assignment and we
    // additionally insert an initialization before the IR body so
    // r[1] holds a known vector)
    prog.instructions.push_back({OpCode::kMov, /*c=*/0, /*a=*/1, /*b=*/0});
    prog.instructions.push_back({OpCode::kMov, /*c=*/1, /*a=*/2, /*b=*/0});
    // sample
    prog.instructions.push_back({OpCode::kSample, /*c=*/2,
                                                    /*a=smpi=*/0,
                                                    /*b=uv=*/4});
    // add
    prog.instructions.push_back({OpCode::kAdd, /*c=*/5, /*a=*/2, /*b=*/1});

    std::string glsl310 = TranslateToGlsl(prog);
    std::string glsl460 = AdaptGlsl310To460Fragment(glsl310);

    // Prepend an initialization of r[1] and r[4] (uv) so the program
    // has a deterministic visual output without binding real resources.
    // Note: GLSL 4.6 fragment shaders allow this assignment via
    // vec4() constant.
    std::string preamble =
        "// r[1] = white tint; r[4] = uv (centered) -- demo-only constants\n"
        "vec4 r[256];\n"
        "void main() {\n"
        "  r[1] = vec4(1.0, 1.0, 1.0, 1.0);\n"
        "  r[4] = vec4(0.5, 0.5, 0.0, 0.0);\n";
    // Insert preamble at the right spot: after the GLSL header lines
    // (which end with `vec4 r[256];` already in the M3-C output), and
    // before the IR body. Easiest: strip the M3-C preamble (everything
    // before `void main()` and the empty `FH1_OUT_COLOR = vec4(0.0);`
    // final assignment) and replace with our own.
    auto main_pos = glsl460.find("void main()");
    if (main_pos == std::string::npos) {
        std::fprintf(stderr, "[m3c-adapter] FATAL: no main() in M3-C output\n");
        return 1;
    }
    // The M3-C output ends with:
    //   FH1_OUT_COLOR = vec4(0.0, 0.0, 0.0, 1.0);
    // }
    // We want to replace the final assignment with `outColor = r[5];`
    // because the test IR is intended to feed r[5] to the colour output.
    auto tail_pos = glsl460.rfind("FH1_OUT_COLOR = vec4(0.0, 0.0, 0.0, 1.0);");
    if (tail_pos == std::string::npos) {
        std::fprintf(stderr, "[m3c-adapter] FATAL: no final assignment in M3-C output\n");
        return 1;
    }
    std::string header = glsl460.substr(0, main_pos);
    // body = everything from "void main() {" up to (but not including)
    // the final FH1_OUT_COLOR = ... line.
    auto body_start = main_pos;
    auto body_end = tail_pos;
    std::string body = glsl460.substr(body_start, body_end - body_start);
    // We want body to include the `void main() {` line and the
    // instructions, but NOT the final assignment.
    // body_end is at the start of the final assignment line. Walk back
    // to the previous newline.
    auto last_nl = body.find_last_of('\n', body_end - 1);
    if (last_nl != std::string::npos) {
        body = glsl460.substr(body_start, last_nl - body_start + 1);
    }
    std::string final_out =
        "  outColor = r[5];\n"
        "}\n";
    std::string result = header + preamble + final_out;
    // Append the IR-generated body lines just before the final assignment.
    // Find the final assignment start inside `preamble` (which already
    // ends with "\n"). Insert body after the last `\n` of the preamble
    // (i.e., between `r[4] = ...` and `outColor = r[5];`).
    auto insert_pos = result.rfind("\n", result.rfind("outColor") - 1) + 1;
    result = result.substr(0, insert_pos) + body + "\n" + result.substr(insert_pos);

    // Write out
    std::ofstream out("/work/projects/m3-c-m3-d-integration/source/m3c_fragment.glsl");
    if (!out) {
        std::fprintf(stderr, "[m3c-adapter] FATAL: cannot open output file\n");
        return 1;
    }
    out << result;
    out.close();

    std::fprintf(stderr, "[m3c-adapter] M3-C GLSL ES 3.10 output:\n");
    std::fprintf(stderr, "---8<---\n%s---8<---\n", glsl310.c_str());
    std::fprintf(stderr, "[m3c-adapter] Adapted GLSL 4.6 output:\n");
    std::fprintf(stderr, "---8<---\n%s---8<---\n", result.c_str());
    std::fprintf(stderr, "[m3c-adapter] wrote /work/projects/m3-c-m3-d-integration/source/m3c_fragment.glsl\n");
    return 0;
}