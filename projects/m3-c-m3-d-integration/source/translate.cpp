// translate.cpp - Adapter CLI for M3-C (Xenos IR -> GLSL ES 3.10) -> GLSL 4.6
//
// Builds a hardcoded Xenos IR fragment program, runs M3-C's
// TranslateToGlsl() on it, adapts the output to GLSL 4.6 fragment
// shader syntax, and writes the result to a file path given on the
// command line.
//
// Adapter rules (sed-equivalent in C++):
//   1. #version 310 es -> #version 460
//   2. drop "precision highp ..." lines
//   3. add `layout(binding = N)` to `uniform sampler2D smpXXX` lines
//      (binding N = sampler index)
//   4. rename `FH1_OUT_COLOR` -> `outColor` (deko3d convention)
//   5. replace the noop final assignment with `outColor = r[K];`
//      where K is the destination register of the last kAdd/kMul/kMad
//      instruction in the IR (a "last write wins" heuristic).
//
// Optional: a 2nd argument `--init-file <path>` injects the contents
// of that file as GLSL statements at the start of main(), BEFORE the
// M3-C-generated IR body. This lets the host load registers from
// vertex varyings or constants so the IR body has data to operate on.

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "xenos_ir.hpp"
#include "xenos_to_glsl.hpp"

using namespace fh1::m3;

namespace {

// Extract the destination register (c field) of the last kAdd / kMul /
// kMad / kFma / kMov instruction in the IR. Returns 0xff if none.
uint8_t LastDestinationOfLastWrite(const IrProgram& prog) {
    for (auto it = prog.instructions.rbegin(); it != prog.instructions.rend(); ++it) {
        switch (it->op) {
            case OpCode::kAdd:
            case OpCode::kMul:
            case OpCode::kMad:
            case OpCode::kFma:
            case OpCode::kMov:
            case OpCode::kSample:
                return it->c;
            default:
                break;
        }
    }
    return 0xff;
}

// Read a file into a string. Returns empty on error.
std::string ReadEntireFile(const std::string& path) {
    std::ifstream in(path);
    if (!in) return std::string();
    std::ostringstream os;
    os << in.rdbuf();
    return os.str();
}

std::string AdaptGlsl310To460(const std::string& glsl310,
                              const IrProgram& prog,
                              const std::string& decl_body = std::string(),
                              const std::string& init_body = std::string()) {
    std::istringstream in(glsl310);
    std::ostringstream out;
    std::string line;

    while (std::getline(in, line)) {
        if (line.rfind("#version", 0) == 0) {
            out << "#version 460\n";
            // Insert declarations right after the version line.
            if (!decl_body.empty()) {
                std::string decl = decl_body;
                if (!decl.empty() && decl.back() != '\n') decl.push_back('\n');
                out << decl << "\n";
            }
            continue;
        }
        if (line.rfind("precision highp", 0) == 0) {
            continue;
        }
        // Add explicit layout(binding=N) to sampler declarations.
        if (line.rfind("uniform sampler2D smp00", 0) == 0) {
            std::string rest = line.substr(strlen("uniform sampler2D smp00"));
            size_t semi = rest.find(';');
            if (semi != std::string::npos) {
                std::string digits = rest.substr(0, semi);
                int idx = std::atoi(digits.c_str());
                out << "layout(binding = " << idx << ") uniform sampler2D smp00" << idx << ";\n";
                continue;
            }
        }
        // Rename output identifier.
        {
            auto pos = line.find("FH1_OUT_COLOR");
            while (pos != std::string::npos) {
                line.replace(pos, std::string("FH1_OUT_COLOR").size(), "outColor");
                pos = line.find("FH1_OUT_COLOR", pos + 8);
            }
        }
        out << line << "\n";
    }

    // Inject init body (if any) right after the opening `{` of main().
    // The M3-C output's structure is:
    //   void main() {
    //     <IR body>
    //     outColor = vec4(0.0, 0.0, 0.0, 1.0);   // noop
    //   }
    // We (a) inject init lines BEFORE the IR body, and (b) replace the
    // noop with the semantic final. Preserve trailing `}`.
    uint8_t k = LastDestinationOfLastWrite(prog);
    std::ostringstream replacement;
    replacement << "  outColor = r[" << static_cast<int>(k) << "];\n";
    std::string final_str = "  outColor = vec4(0.0, 0.0, 0.0, 1.0);\n";
    auto final_pos = out.str().rfind(final_str);
    if (final_pos == std::string::npos) {
        return out.str();
    }
    auto after_noop = final_pos + final_str.size();
    std::string result = out.str().substr(0, final_pos) + replacement.str()
                       + out.str().substr(after_noop);
    if (!init_body.empty()) {
        // Insert init body right after the `void main() {` line.
        auto main_open = result.find("void main() {");
        if (main_open != std::string::npos) {
            auto insert_pos = main_open + std::string("void main() {").size() + 1;
            // append newline if init body doesn't already end with one.
            std::string body = init_body;
            if (!body.empty() && body.back() != '\n') body.push_back('\n');
            result = result.substr(0, insert_pos) + "\n" + body
                   + result.substr(insert_pos);
        }
    }
    return result;
}

IrProgram BuildTestIrFragment() {
    IrProgram prog;
    prog.samplers.push_back("diffuse");
    // r[0] = r[1]
    // r[5] = r[0] * r[4]
    // r[2] = texture(smp000, r[3].xy)
    // r[6] = r[5] + r[2]
    // final: outColor = r[6]
    prog.instructions.push_back({OpCode::kMov, /*c=*/0, /*a=*/1, /*b=*/0});
    prog.instructions.push_back({OpCode::kMul, /*c=*/5, /*a=*/0, /*b=*/4});
    prog.instructions.push_back({OpCode::kSample, /*c=*/2,
                                                      /*a=smpi=*/0,
                                                      /*b=uv=*/3});
    prog.instructions.push_back({OpCode::kAdd, /*c=*/6, /*a=*/5, /*b=*/2});
    return prog;
}

// IR used by the full-demo project (m3-c-m3-d-full-demo). It reads
// vertex color from r[4] (set by the host's init block) and writes
// a tinted version to r[0], which becomes outColor.
IrProgram BuildFullDemoIrFragment() {
    IrProgram prog;
    // No samplers (the full-demo vertex shader doesn't bind a texture).
    // r[0] = r[4]                (vertex color pass-through)
    // r[5] = r[0] * r[1]         (apply tint from r[1])
    // final: outColor = r[5]
    prog.instructions.push_back({OpCode::kMov, /*c=*/0, /*a=*/4, /*b=*/0});
    prog.instructions.push_back({OpCode::kMul, /*c=*/5, /*a=*/0, /*b=*/1});
    return prog;
}

void PrintUsage(const char* argv0) {
    std::fprintf(stderr,
        "usage: %s <output.glsl> [--init-file <path>] [--ir basic|full]\n"
        "  --ir basic : default test IR (4 ops + 1 sampler + 4 regs)\n"
        "  --ir full  : full-demo IR (mov + mul on r[4] and r[1])\n",
        argv0);
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 2) {
        PrintUsage(argv[0]);
        return 2;
    }
    std::string out_path = argv[1];
    std::string init_file;
    std::string decl_file;
    std::string ir_kind = "basic";

    for (int i = 2; i < argc; ++i) {
        std::string a = argv[i];
        if (a == "--init-file") {
            if (i + 1 >= argc) { PrintUsage(argv[0]); return 2; }
            init_file = argv[++i];
        } else if (a == "--decl-file") {
            if (i + 1 >= argc) { PrintUsage(argv[0]); return 2; }
            decl_file = argv[++i];
        } else if (a == "--ir") {
            if (i + 1 >= argc) { PrintUsage(argv[0]); return 2; }
            ir_kind = argv[++i];
        } else {
            std::fprintf(stderr, "unknown arg: %s\n", a.c_str());
            PrintUsage(argv[0]);
            return 2;
        }
    }

    IrProgram prog = (ir_kind == "full") ? BuildFullDemoIrFragment()
                                          : BuildTestIrFragment();

    std::string init_body;
    std::string decl_body;
    if (!init_file.empty()) {
        init_body = ReadEntireFile(init_file);
        if (init_body.empty()) {
            std::fprintf(stderr, "[m3c-translate] init file empty or unreadable: %s\n",
                         init_file.c_str());
            return 1;
        }
    }
    if (!decl_file.empty()) {
        decl_body = ReadEntireFile(decl_file);
        if (decl_body.empty()) {
            std::fprintf(stderr, "[m3c-translate] decl file empty or unreadable: %s\n",
                         decl_file.c_str());
            return 1;
        }
    }

    std::string glsl310 = TranslateToGlsl(prog);
    std::string glsl460 = AdaptGlsl310To460(glsl310, prog, decl_body, init_body);

    std::ofstream out(out_path);
    if (!out) {
        std::fprintf(stderr, "[m3c-translate] cannot open %s\n", out_path.c_str());
        return 1;
    }
    out << glsl460;
    out.close();

    std::fprintf(stderr, "[m3c-translate] ir_kind=%s init_file=%s Wrote %s (%zu bytes)\n",
                 ir_kind.c_str(),
                 init_file.empty() ? "(none)" : init_file.c_str(),
                 out_path.c_str(),
                 glsl460.size());
    std::fprintf(stderr, "--- BEGIN ---\n%s--- END ---\n", glsl460.c_str());
    return 0;
}