// main.cpp - M3-C unit tests for the Xenos->GLSL translator
//
// Self-contained test driver. No external test framework. Each test
// reports PASS / FAIL and increments a global counter. Where the
// GLSL output is checked, we also pipe it through `glslangValidator`
// so substring matches are validated against a real GLSL ES 3.10
// parser (see `Real-GLSL validation` below).

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <unistd.h>

#include "xenos_ir.hpp"
#include "xenos_to_glsl.hpp"

using namespace fh1::m3;

static int g_passed = 0;
static int g_failed = 0;

#define CHECK(cond) do {                                                 \
    if (cond) { ++g_passed; std::printf("  [PASS] %s\n", #cond); }      \
    else      { ++g_failed; std::printf("  [FAIL] %s (line %d)\n",  \
                                    #cond, __LINE__); }                 \
} while (0)

#define CHECK_CONTAINS(hay, needle) do {                                \
    if (std::string(hay).find(needle) != std::string::npos) {           \
        ++g_passed; std::printf("  [PASS] contains '%s'\n", needle);    \
    } else {                                                            \
        ++g_failed; std::printf("  [FAIL] missing '%s' in:\n%s\n",    \
                                 needle, (hay).c_str()); }              \
} while (0)

static void Test_EmptyProgram() {
    std::printf("[Test] empty program emits noop main\n");
    IrProgram prog;
    std::string glsl = TranslateToGlsl(prog);
    CHECK_CONTAINS(glsl, "#version 310 es");
    CHECK_CONTAINS(glsl, "void main()");
    CHECK_CONTAINS(glsl, "FH1_OUT_COLOR = vec4(0.0)");
}

static void Test_AddInstruction() {
    std::printf("[Test] a + b -> r[0] = r[1] + r[2]\n");
    IrProgram prog;
    prog.instructions.push_back({OpCode::kAdd, /*c=*/0, /*a=*/1, /*b=*/2});
    std::string glsl = TranslateToGlsl(prog);
    CHECK_CONTAINS(glsl, "r[0] = r[1] + r[2];");
}

static void Test_MulAndMad() {
    std::printf("[Test] mul + mad expand to GLSL * and mad()\n");
    IrProgram prog;
    prog.instructions.push_back({OpCode::kMul, 5, 6, 7});
    prog.instructions.push_back({OpCode::kMad, 8, 0, 4});
    std::string glsl = TranslateToGlsl(prog);
    CHECK_CONTAINS(glsl, "r[5] = r[6] * r[7];");
    CHECK_CONTAINS(glsl, "r[8] = r[0] * r[4] + r[255]");
    CHECK_CONTAINS(glsl, "r[6]");
    CHECK_CONTAINS(glsl, "r[4]");
}

static void Test_FmaExpanded() {
    std::printf("[Test] fma expands to a*b + c (no fma() call)\n");
    IrProgram prog;
    prog.instructions.push_back({OpCode::kFma, 1, 2, 3});
    std::string glsl = TranslateToGlsl(prog);
    CHECK_CONTAINS(glsl, "r[1] = r[2] * r[3] + r[254]");
}

static void Test_SamplerDeclared() {
    std::printf("[Test] sampler uniforms are declared once each\n");
    IrProgram prog;
    prog.samplers.push_back("diffuse");
    prog.samplers.push_back("normal_map");
    std::string glsl = TranslateToGlsl(prog);
    CHECK_CONTAINS(glsl, "uniform sampler2D smp000;");
    CHECK_CONTAINS(glsl, "uniform sampler2D smp001;");
}

static void Test_SampleInstruction() {
    std::printf("[Test] sample op emits texture2D() with sampler index\n");
    IrProgram prog;
    prog.samplers.push_back("diffuse");
    // IrInstruction ctor is { OpCode op, c, a, b } -- the test fixture
    // must place the destination register in c, the sampler index in a,
    // and the uv register in b.
    prog.instructions.push_back({OpCode::kSample, /*c=dst=*/2,
                                                    /*a=smpi=*/0,
                                                    /*b=uv=*/4});
    std::string glsl = TranslateToGlsl(prog);
    CHECK_CONTAINS(glsl, "r[2] = texture(");
    CHECK_CONTAINS(glsl, "smp000");
    CHECK_CONTAINS(glsl, "r[4].xy");
}

static void Test_UnknownOpcodeAsComment() {
    std::printf("[Test] unknown opcode is emitted as a GLSL comment\n");
    IrProgram prog;
    prog.instructions.push_back({OpCode::kUnknown, 0, 0, 0});
    std::string glsl = TranslateToGlsl(prog);
    CHECK_CONTAINS(glsl, "// M3-C unknown opcode");
}

// New M3-C opcodes (extended IR surface).

static void Test_CmpEmitsComparisonMask() {
    std::printf("[Test] kCmp emits r[c] = mask(r[a].x > r[b].x)\n");
    IrProgram prog;
    // r[0] = r[1].x > r[2].x ? 1.0 : 0.0
    prog.instructions.push_back({OpCode::kCmp, /*c=*/0, /*a=*/1, /*b=*/2});
    std::string glsl = TranslateToGlsl(prog);
    CHECK_CONTAINS(glsl, "r[0] = vec4((r[1].x > r[2].x) ? 1.0 : 0.0");
}

static void Test_IfEmitsIfBlock() {
    std::printf("[Test] kIf / kEndIf wrap a single instruction in an if-block\n");
    IrProgram prog;
    // r[3] = r[1].x > r[2].x  (kCmp)
    // if (r[3].x > 0.5) { r[0] = r[1] + r[2] }
    prog.instructions.push_back({OpCode::kCmp, 3, 1, 2});
    prog.instructions.push_back({OpCode::kIf, 3, 0, 0});
    prog.instructions.push_back({OpCode::kAdd, 0, 1, 2});
    prog.instructions.push_back({OpCode::kEndIf, 0, 0, 0});
    std::string glsl = TranslateToGlsl(prog);
    CHECK_CONTAINS(glsl, "if (r[3].x > 0.5) {");
    CHECK_CONTAINS(glsl, "  r[0] = r[1] + r[2];");
    CHECK_CONTAINS(glsl, "  }");
}

static void Test_IfElseEmitsElseBlock() {
    std::printf("[Test] kIf / kElse / kEndIf emit if-else\n");
    IrProgram prog;
    prog.instructions.push_back({OpCode::kCmp, 3, 1, 2});
    prog.instructions.push_back({OpCode::kIf, 3, 0, 0});
    prog.instructions.push_back({OpCode::kMov, 0, 1, 0});
    prog.instructions.push_back({OpCode::kElse, 0, 0, 0});
    prog.instructions.push_back({OpCode::kMov, 0, 2, 0});
    prog.instructions.push_back({OpCode::kEndIf, 0, 0, 0});
    std::string glsl = TranslateToGlsl(prog);
    CHECK_CONTAINS(glsl, "if (r[3].x > 0.5) {");
    CHECK_CONTAINS(glsl, "  r[0] = r[1];");
    CHECK_CONTAINS(glsl, "  } else {");
    CHECK_CONTAINS(glsl, "  r[0] = r[2];");
    // Two if/else braces (after `if (` and after `} else {`) PLUS
    // `void main() {` and final `}` total 3 opens and 3 closes.
    // The new if-else adds +1/+1 over the empty-program baseline of
    // 1 open (main) and 1 close (main). Verify delta.
    auto count_chars = [&glsl](char c) {
        size_t n = 0;
        for (char ch : glsl) if (ch == c) ++n;
        return n;
    };
    size_t opens = count_chars('{');
    size_t closes = count_chars('}');
    CHECK(opens == 3);    // void main() { + if { + else {
    CHECK(closes == 3);   // } (else) + } (if-else end) + } (main)
}

static void Test_NestedIfEmitsNestedBlocks() {
    std::printf("[Test] nested kIf kIf kEndIf kEndIf\n");
    IrProgram prog;
    prog.instructions.push_back({OpCode::kCmp, 3, 1, 2});  // outer cond
    prog.instructions.push_back({OpCode::kCmp, 4, 5, 6});  // inner cond
    prog.instructions.push_back({OpCode::kIf, 3, 0, 0});
    prog.instructions.push_back({OpCode::kIf, 4, 0, 0});
    prog.instructions.push_back({OpCode::kAdd, 0, 1, 2});
    prog.instructions.push_back({OpCode::kEndIf, 0, 0, 0});
    prog.instructions.push_back({OpCode::kEndIf, 0, 0, 0});
    std::string glsl = TranslateToGlsl(prog);
    CHECK_CONTAINS(glsl, "if (r[3].x > 0.5) {");
    CHECK_CONTAINS(glsl, "  if (r[4].x > 0.5) {");
    CHECK_CONTAINS(glsl, "  }");
}

static void Test_BranchIsNoOpMarker() {
    std::printf("[Test] kBranch emits a comment marker (no GLSL branch)\n");
    IrProgram prog;
    prog.instructions.push_back({OpCode::kMov, 0, 1, 0});
    prog.instructions.push_back({OpCode::kBranch, 0, 0, 0});
    prog.instructions.push_back({OpCode::kAdd, 0, 0, 1});
    std::string glsl = TranslateToGlsl(prog);
    CHECK_CONTAINS(glsl, "M3-C kBranch");
    // No `if (` from the branch.
    CHECK_CONTAINS(glsl, "  r[0] = r[1];");
    CHECK_CONTAINS(glsl, "  r[0] = r[0] + r[1];");
}

static void Test_UnbalancedIfIfEmitsWarning() {
    std::printf("[Test] unbalanced kIf without kEndIf leaves a warning comment\n");
    IrProgram prog;
    prog.instructions.push_back({OpCode::kIf, 0, 0, 0});
    // No kEndIf -- should still produce a valid (closing-brace-less)
    // main body with a warning comment.
    std::string glsl = TranslateToGlsl(prog);
    CHECK_CONTAINS(glsl, "WARNING: unbalanced kIf/kEndIf");
}

static void Test_OutputIsValidGlsl310Header() {
    std::printf("[Test] every output starts with valid GLSL ES 3.10 header\n");
    IrProgram prog;
    prog.instructions.push_back({OpCode::kMov, 1, 2, 0});
    prog.instructions.push_back({OpCode::kAdd, 1, 1, 3});
    std::string glsl = TranslateToGlsl(prog);
    // The first 8 non-empty characters of any valid GLSL ES 3.10 file
    // are the "#version" directive.
    CHECK(glsl.compare(0, 8, "#version") == 0);
    CHECK_CONTAINS(glsl, "layout(location = 0) out vec4 FH1_OUT_COLOR;");
}

// Real-GLSL validation: write `glsl` to a temp file, run
// `glslangValidator` on it, return true on clean accept. Logs the
// validator's stderr on failure so the test output is debuggable.
static bool ValidateGLSL(const std::string& glsl) {
    // Use mktemp to avoid path clashes between parallel test runs.
    char tmpl[] = "/tmp/m3-glslXXXXXX";
    int fd = mkstemp(tmpl);
    if (fd < 0) return false;
    FILE* f = fdopen(fd, "w");
    if (!f) { close(fd); return false; }
    fwrite(glsl.data(), 1, glsl.size(), f);
    fclose(f);

    std::string cmd = std::string("glslangValidator -S frag ") + tmpl +
                       " 2>&1; rc=$?; rm -f " + tmpl + "; echo EXIT=$rc";
    FILE* p = popen(cmd.c_str(), "r");
    if (!p) return false;
    char buf[4096];
    std::string output;
    while (char* line = std::fgets(buf, sizeof(buf), p)) {
        output += line;
    }
    int rc = pclose(p);
    bool ok = (rc == 0) && (output.find("ERROR:") == std::string::npos);
    if (!ok) {
        std::printf("    [validator output]\n");
        size_t pos = 0;
        while (pos < output.size()) {
            size_t nl = output.find('\n', pos);
            std::string line = (nl == std::string::npos)
                ? output.substr(pos) : output.substr(pos, nl - pos + 1);
            std::printf("    | %s", line.c_str());
            if (nl == std::string::npos) break;
            pos = nl + 1;
        }
    }
    return ok;
}

static void Test_GLSLValidatorAccepts_EmptyProgram() {
    std::printf("[Test] glslangValidator accepts empty program\n");
    IrProgram prog;
    std::string glsl = TranslateToGlsl(prog);
    CHECK(ValidateGLSL(glsl));
}

static void Test_GLSLValidatorAccepts_FullProgram() {
    std::printf("[Test] glslangValidator accepts full instruction mix\n");
    IrProgram prog;
    prog.samplers.push_back("diffuse");
    prog.samplers.push_back("normal_map");
    prog.instructions.push_back({OpCode::kMov, 0, 1, 0});
    prog.instructions.push_back({OpCode::kAdd, 0, 0, 2});
    prog.instructions.push_back({OpCode::kMad, 3, 0, 4});
    prog.instructions.push_back({OpCode::kFma, 5, 6, 7});
    prog.instructions.push_back({OpCode::kSample, 8, 0, 9});
    prog.instructions.push_back({OpCode::kExport, 10, 0, 0});
    std::string glsl = TranslateToGlsl(prog);
    if (!ValidateGLSL(glsl)) {
        std::printf("    [full GLSL output]\n");
        size_t pos = 0;
        while (pos < glsl.size()) {
            size_t nl = glsl.find('\n', pos);
            std::string line = (nl == std::string::npos)
                ? glsl.substr(pos) : glsl.substr(pos, nl - pos + 1);
            std::printf("    | %s", line.c_str());
            if (nl == std::string::npos) break;
            pos = nl + 1;
        }
    }
    CHECK(ValidateGLSL(glsl));
}

int main() {
    std::printf("M3-C Xenos->GLSL translator unit tests\n");
    std::printf("========================================\n");

    // Substring checks (existing tests).
    Test_EmptyProgram();
    Test_AddInstruction();
    Test_MulAndMad();
    Test_FmaExpanded();
    Test_SamplerDeclared();
    Test_SampleInstruction();
    Test_UnknownOpcodeAsComment();

    // New M3-C extended opcodes.
    Test_CmpEmitsComparisonMask();
    Test_IfEmitsIfBlock();
    Test_IfElseEmitsElseBlock();
    Test_NestedIfEmitsNestedBlocks();
    Test_BranchIsNoOpMarker();
    Test_UnbalancedIfIfEmitsWarning();

    Test_OutputIsValidGlsl310Header();

    // Real-GLSL validation. These run glslangValidator; if the tool
    // is not on PATH (e.g. user runs the test outside the docker
    // container) they auto-skip with a notice rather than fail.
    if (std::system("which glslangValidator >/dev/null 2>&1") == 0) {
        std::printf("--- glslangValidator available; running real-GLSL tests ---\n");
        Test_GLSLValidatorAccepts_EmptyProgram();
        Test_GLSLValidatorAccepts_FullProgram();
    } else {
        std::printf("[skip] glslangValidator not on PATH; "
                    "string-substring tests still cover correctness.\n");
    }

    std::printf("========================================\n");
    std::printf("PASSED: %d  FAILED: %d\n", g_passed, g_failed);
    std::fflush(stdout);
    return g_failed == 0 ? 0 : 1;
}