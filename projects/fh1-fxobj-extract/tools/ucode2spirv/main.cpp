// SPDX-License-Identifier: BSD-3-Clause
// ucode2spirv — batch translate FH1 Xenos ucode.bin to SPIR-V using ReXGlue.
//
// Usage:
//   ucode2spirv <ucode_dir> <spirv_out_dir> [--limit N] [--sample-only]
//
// Each input pair is <name>.ucode.bin + <name>.ucode.meta.json (see
// projects/fh1-fxobj-extract/tools/fxobj_extract_ucode.py). The .bin file
// holds the big-endian Xenos microcode dword stream (already swapped to guest
// byte order on disk). The .meta.json provides ucode_data_hash_xxh3_64 and
// xenos_shader_type.value.
//
// Output: one .spv per .bin plus a translation_summary.json describing
// successes and failures. Failures do not abort the run.
//
// Build (Linux, ReXGlue SDK with REXGLUE_USE_VULKAN=ON):
//   see tools/ucode2spirv/CMakeLists.txt — links against rexgpu-xenos + rexruntime
//   static libs. Docker image `fh1-rexglue-host:latest` already produces both.
//
// Smoke test on 5 samples:
//   ucode2spirv <ucode> <out> --limit 5

#include <cstdio>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <optional>
#include <string>
#include <string_view>
#include <vector>
#include <csignal>
#include <csetjmp>

#include "rex/graphics/pipeline/shader/spirv.h"
#include "rex/graphics/pipeline/shader/spirv_translator.h"
#include "rex/graphics/pipeline/shader/translator.h"
#include "rex/graphics/xenos.h"
#include "rex/string/buffer.h"

namespace fs = std::filesystem;

namespace {

// Per-shader recovery: translator.cpp's `assert(...)` calls abort(); some
// fetch paths also SIGSEGV on unexpected ucode. Without this guard, a single
// bad ucode would kill the whole batch. We use sigsetjmp/siglongjmp to
// recover. NB: longjmp out of SIGSEGV handler is undefined behaviour per
// POSIX, but in practice works on Linux x86_64 for batch tools — the
// alternative (fork per shader) is too heavy for 2920 entries.
jmp_buf g_shader_jump;
volatile sig_atomic_t g_in_shader = 0;
sighandler_t g_prev_sigabrt = SIG_DFL;
sighandler_t g_prev_sigsegv = SIG_DFL;
sighandler_t g_prev_sigbus = SIG_DFL;
sighandler_t g_prev_sigfpe = SIG_DFL;

void ShaderCrashHandler(int sig) {
  if (g_in_shader) {
    siglongjmp(g_shader_jump, sig);
  }
  // Re-raise to default behavior if it happens outside a guarded section.
  std::signal(sig, SIG_DFL);
  raise(sig);
}

struct AbortGuard {
  AbortGuard() {
    g_prev_sigabrt = std::signal(SIGABRT, ShaderCrashHandler);
    g_prev_sigsegv = std::signal(SIGSEGV, ShaderCrashHandler);
    g_prev_sigbus = std::signal(SIGBUS, ShaderCrashHandler);
    g_prev_sigfpe = std::signal(SIGFPE, ShaderCrashHandler);
    g_in_shader = 1;
  }
  ~AbortGuard() {
    g_in_shader = 0;
    std::signal(SIGABRT, g_prev_sigabrt);
    std::signal(SIGSEGV, g_prev_sigsegv);
    std::signal(SIGBUS, g_prev_sigbus);
    std::signal(SIGFPE, g_prev_sigfpe);
  }
};

struct Meta {
  uint64_t ucode_data_hash = 0;
  int xenos_shader_type_value = -1;
  std::string profile;
  std::string shader_name;
};

struct FailureRecord {
  std::string path;
  std::string reason;
};

bool ParseMeta(const fs::path& json_path, Meta* out) {
  std::ifstream f(json_path);
  if (!f) return false;
  std::string content((std::istreambuf_iterator<char>(f)),
                       std::istreambuf_iterator<char>());

  auto find_u64 = [&content](std::string_view key) -> std::optional<uint64_t> {
    auto k = std::string(key);
    auto pos = content.find("\"" + k + "\"");
    if (pos == std::string::npos) return std::nullopt;
    pos = content.find(':', pos);
    if (pos == std::string::npos) return std::nullopt;
    pos++;
    while (pos < content.size() && (content[pos] == ' ' || content[pos] == '\t')) pos++;
    uint64_t v = 0;
    bool any = false;
    while (pos < content.size() && content[pos] >= '0' && content[pos] <= '9') {
      v = v * 10 + (content[pos] - '0');
      pos++;
      any = true;
    }
    return any ? std::optional<uint64_t>(v) : std::nullopt;
  };

  auto find_int = [&content, &find_u64](std::string_view key) -> std::optional<int> {
    auto u = find_u64(key);
    if (!u) return std::nullopt;
    if (*u > static_cast<uint64_t>(INT32_MAX)) return std::nullopt;
    return static_cast<int>(*u);
  };

  auto find_quoted = [&content](std::string_view key) -> std::string {
    auto k = std::string(key);
    auto pos = content.find("\"" + k + "\"");
    if (pos == std::string::npos) return {};
    pos = content.find(':', pos);
    if (pos == std::string::npos) return {};
    pos++;
    while (pos < content.size() && (content[pos] == ' ' || content[pos] == '\t')) pos++;
    if (pos >= content.size() || content[pos] != '"') return {};
    pos++;
    std::string out;
    while (pos < content.size() && content[pos] != '"') {
      if (content[pos] == '\\' && pos + 1 < content.size()) {
        out.push_back(content[pos + 1]);
        pos += 2;
      } else {
        out.push_back(content[pos++]);
      }
    }
    return out;
  };

  if (auto h = find_u64("ucode_data_hash_xxh3_64")) {
    out->ucode_data_hash = *h;
  } else {
    return false;
  }

  // xenos_shader_type.value is nested under "xenos_shader_type":{"value":N}
  {
    auto pos = content.find("\"xenos_shader_type\"");
    if (pos != std::string::npos) {
      pos = content.find("\"value\"", pos);
      if (pos != std::string::npos) {
        pos = content.find(':', pos);
        if (pos != std::string::npos) {
          pos++;
          while (pos < content.size() && (content[pos] == ' ' || content[pos] == '\t')) pos++;
          int v = 0;
          bool any = false;
          while (pos < content.size() && content[pos] >= '0' && content[pos] <= '9') {
            v = v * 10 + (content[pos] - '0');
            pos++;
            any = true;
          }
          if (any) out->xenos_shader_type_value = v;
        }
      }
    }
  }

  out->profile = find_quoted("profile");
  out->shader_name = find_quoted("shader_name");
  return true;
}

std::vector<uint8_t> ReadFile(const fs::path& p) {
  std::ifstream f(p, std::ios::binary);
  if (!f) return {};
  f.seekg(0, std::ios::end);
  std::streamsize n = f.tellg();
  f.seekg(0, std::ios::beg);
  std::vector<uint8_t> buf(static_cast<size_t>(n));
  if (n > 0) f.read(reinterpret_cast<char*>(buf.data()), n);
  return buf;
}

bool WriteFile(const fs::path& p, const std::vector<uint8_t>& bytes) {
  std::ofstream f(p, std::ios::binary);
  if (!f) return false;
  if (!bytes.empty()) {
    f.write(reinterpret_cast<const char*>(bytes.data()),
            static_cast<std::streamsize>(bytes.size()));
  }
  return f.good();
}

const char* StageName(int v) {
  return v == 0 ? "vert" : (v == 1 ? "frag" : "unknown");
}

}  // namespace

int main(int argc, char** argv) {
  if (argc < 3) {
    std::fprintf(stderr,
                 "Usage: %s <ucode_dir> <spirv_out_dir> [--limit N]\n", argv[0]);
    return 2;
  }

  fs::path ucode_dir = argv[1];
  fs::path out_dir = argv[2];
  size_t limit = 0;
  for (int i = 3; i < argc; ++i) {
    if (std::strcmp(argv[i], "--limit") == 0 && i + 1 < argc) {
      limit = static_cast<size_t>(std::strtoull(argv[++i], nullptr, 10));
    }
  }

  std::error_code ec;
  fs::create_directories(out_dir, ec);
  if (ec) {
    std::fprintf(stderr, "create_directories(%s) failed: %s\n",
                 out_dir.string().c_str(), ec.message().c_str());
    return 2;
  }

  // Single shared translator; uses Features(true) which is offline (no Vulkan
  // device required) and emits SPIR-V 1.5 with every supported feature on.
  // CreateDepthOnlyFragmentShader is the official no-Vulkan usage example.
  rex::graphics::SpirvShaderTranslator translator(
      rex::graphics::SpirvShaderTranslator::Features(true),
      /*native_2x_msaa_with_attachments=*/false,
      /*native_2x_msaa_no_attachments=*/false,
      /*edram_fragment_shader_interlock=*/false);

  std::vector<fs::path> bin_files;
  for (auto& entry : fs::recursive_directory_iterator(ucode_dir, ec)) {
    if (!entry.is_regular_file()) continue;
    auto p = entry.path();
    if (p.extension() == ".bin") {
      bin_files.push_back(p);
    }
  }
  std::sort(bin_files.begin(), bin_files.end());

  std::vector<FailureRecord> failures;
  size_t ok = 0;
  size_t total = bin_files.size();
  if (limit && limit < total) total = limit;

  for (size_t i = 0; i < total; ++i) {
    const auto& bin_path = bin_files[i];
    fs::path meta_path = bin_path;
    meta_path.replace_extension(".meta.json");
    // Some workflows produce .ucode.bin + .ucode.meta.json (double dot).
    if (!fs::exists(meta_path)) {
      auto alt = bin_path;
      alt += ".meta.json";
      if (fs::exists(alt)) meta_path = alt;
    }

    Meta meta;
    if (!ParseMeta(meta_path, &meta)) {
      failures.push_back({bin_path.string(), "meta parse failed"});
      continue;
    }
    if (meta.xenos_shader_type_value != 0 &&
        meta.xenos_shader_type_value != 1) {
      failures.push_back({bin_path.string(),
                         "unknown xenos_shader_type.value=" +
                             std::to_string(meta.xenos_shader_type_value)});
      continue;
    }

    auto bytes = ReadFile(bin_path);
    if (bytes.empty()) {
      failures.push_back({bin_path.string(), "empty or missing .bin"});
      continue;
    }
    if ((bytes.size() % 4) != 0) {
      failures.push_back({bin_path.string(),
                         "size not multiple of 4 (got " +
                             std::to_string(bytes.size()) + ")"});
      continue;
    }
    size_t dword_count = bytes.size() / 4;
    const uint32_t* dwords =
        reinterpret_cast<const uint32_t*>(bytes.data());

    auto shader_type = static_cast<rex::graphics::xenos::ShaderType>(
        meta.xenos_shader_type_value);

    rex::graphics::SpirvShader shader(shader_type, meta.ucode_data_hash,
                                      dwords, dword_count,
                                      std::endian::big);

    rex::string::StringBuffer disasm_buf;
    if (sigsetjmp(g_shader_jump, 1) != 0) {
      failures.push_back(
          {bin_path.string(), "SIGCRASH in AnalyzeUcode (signal)"});
      continue;
    }
    {
      AbortGuard guard;
      shader.AnalyzeUcode(disasm_buf);
    }  // end AbortGuard

    uint64_t modification =
        (shader_type == rex::graphics::xenos::ShaderType::kVertex)
            ? translator.GetDefaultVertexShaderModification(
                  /*dynamic_state=*/0)
            : translator.GetDefaultPixelShaderModification(/*variant=*/0);

    auto* translation_ptr = shader.GetOrCreateTranslation(modification);
    if (!translation_ptr) {
      failures.push_back({bin_path.string(),
                          "GetOrCreateTranslation returned null"});
      continue;
    }
    auto& translation = *translation_ptr;

    if (sigsetjmp(g_shader_jump, 1) != 0) {
      failures.push_back(
          {bin_path.string(), "SIGCRASH in translation (signal)"});
      continue;
    }
    {
      AbortGuard guard;
      bool ok = translator.TranslateAnalyzedShader(translation);
      if (!ok) {
        std::string reason = "TranslateAnalyzedShader=false";
        if (!translation.errors().empty()) {
          reason += ": ";
          for (auto& e : translation.errors()) {
            reason += e.message;
            reason += "; ";
          }
        }
        failures.push_back({bin_path.string(), reason});
        continue;
      }
    }  // end AbortGuard
    if (!translation.is_valid() || translation.translated_binary().empty()) {
      failures.push_back({bin_path.string(),
                          "translation empty/invalid (likely depth-only path)"});
      continue;
    }

    // Output: <ucode_stem>.spv, with stage suffix to avoid collisions.
    fs::path rel = fs::relative(bin_path, ucode_dir);
    fs::path out_path = out_dir / rel;
    out_path.replace_extension("");
    out_path += ".spv";
    fs::create_directories(out_path.parent_path(), ec);

    if (!WriteFile(out_path, translation.translated_binary())) {
      failures.push_back({bin_path.string(), "write failed: " + out_path.string()});
      continue;
    }
    ok++;

    if ((ok % 100) == 0 || i + 1 == total) {
      std::fprintf(stderr, "[%zu/%zu] ok=%zu fail=%zu last=%s\n",
                   i + 1, total, ok, failures.size(),
                   rel.string().c_str());
    }
  }

  // Write summary.json
  fs::path summary = out_dir / "translation_summary.json";
  std::ofstream sf(summary);
  sf << "{\n  \"total\": " << total << ",\n  \"ok\": " << ok
     << ",\n  \"failed\": " << failures.size() << ",\n  \"failures\": [\n";
  for (size_t i = 0; i < failures.size(); ++i) {
    sf << "    {\"path\": \"" << failures[i].path
       << "\", \"reason\": \"" << failures[i].reason << "\"}";
    if (i + 1 < failures.size()) sf << ",";
    sf << "\n";
  }
  sf << "  ]\n}\n";
  sf.close();

  std::fprintf(stderr, "DONE ok=%zu fail=%zu out=%s\n", ok, failures.size(),
               summary.string().c_str());
  return failures.empty() ? 0 : 1;
}