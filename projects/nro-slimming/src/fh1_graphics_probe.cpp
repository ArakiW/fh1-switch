// ============================================================================
// COMPILE PROBE, 2026-10-19.  Decides Option A vs Option B for the graphics
// bring-up, before a single line of the real implementation is written.
//
// WHY A PROBE AND NOT JUST READ THE HEADERS
//   graphics_system.h and command_processor.h both include <rex/ui/presenter.h>,
//   which is ~50 KB and pulls in <thread> / <condition_variable> / <mutex>.
//   This project has NEVER compiled a single src/graphics/*.cpp on devkitA64 --
//   every build artefact on disk comes from a linux-amd64 host build.  So "the
//   headers look includable" is not evidence; the only evidence is whether the
//   Switch cross toolchain accepts them.
//
//   If this compiles AND links: take Option A (inherit GraphicsSystem and
//   CommandProcessor) and implement the 4 CommandProcessor hooks plus a real
//   CreateCommandProcessor().
//   If it does not: Option B, which means hand-copying ~100 lines out of
//   upstream graphics_system.cpp.
//
// WHAT IS DELIBERATELY NOT HERE
//   No deko3d calls, no IGraphicsSystem::CreateCommandProcessor returning
//   nullptr.  graphics_system.cpp:133-134 calls command_processor_->Initialize()
//   with NO null check, so a nullptr-returning factory is not a stub -- it is a
//   crash the moment SetupGuestGpu runs.  The probe therefore instantiates the
//   factories with a real object, which is also what the real fix must do.
//
// HOW TO RUN IT
//   docker run --rm -e DEVKITPRO=/opt/devkitpro -v "E:\AI\FH1_SWITCH:/work" \
//     -w /work devkitpro/devkita64:latest bash /work/eden-test/syntax-main.sh
//   (syntax-main.sh includes this file in its TU list)
// ============================================================================

#include <memory>
#include <string>

#include <rex/graphics/graphics_system.h>
#include <rex/graphics/command_processor.h>

// Minimal concrete CommandProcessor: exactly the SIX pure virtuals the base
// declares.  The first version of this probe guessed four of them and the
// compiler listed the real ones, which is the whole point of running it before
// writing the implementation:
//
//   :142  bool SetupContext()                                       = 0
//   :143  void ShutdownContext()                                    = 0
//   :110  void IssueSwap(uint32_t frontbuffer_ptr,
//                        uint32_t frontbuffer_width,
//                        uint32_t frontbuffer_height)               = 0
//   :217  Shader* LoadShader(xenos::ShaderType, uint32_t guest_address,
//                            const uint32_t* host_address,
//                            uint32_t dword_count)                   = 0
//   :220  bool IssueDraw(xenos::PrimitiveType prim_type,
//                        uint32_t index_count,
//                        IndexBufferInfo* index_buffer_info,
//                        bool major_mode_explicit)                  = 0
//   :222  bool IssueCopy()                                          = 0
//
// The briefing I wrote for this said four pure virtuals and that IssueSwap and
// LoadShader had default implementations. Both were wrong; the header is the
// only authority and it was cheaper to read than to be wrong about.
namespace probe {

class ProbeCommandProcessor final : public rex::graphics::CommandProcessor {
 public:
  // The base has NO default constructor (command_processor.h:84):
  //   CommandProcessor(GraphicsSystem* graphics_system, system::KernelState* kernel_state);
  // Both are null in the probe; the real subclass forwards the same pair, which is
  // the second reason CreateCommandProcessor cannot simply `return nullptr`.
  ProbeCommandProcessor(rex::graphics::GraphicsSystem* gs,
                        rex::system::KernelState* ks)
      : rex::graphics::CommandProcessor(gs, ks) {}
  ~ProbeCommandProcessor() override = default;

  bool SetupContext() override { return true; }
  void ShutdownContext() override {}

  void IssueSwap(uint32_t frontbuffer_ptr, uint32_t frontbuffer_width,
                 uint32_t frontbuffer_height) override {
    (void)frontbuffer_ptr;
    (void)frontbuffer_width;
    (void)frontbuffer_height;
  }

  rex::graphics::Shader* LoadShader(rex::graphics::xenos::ShaderType shader_type,
                                    uint32_t guest_address,
                                    const uint32_t* host_address,
                                    uint32_t dword_count) override {
    (void)shader_type;
    (void)guest_address;
    (void)host_address;
    (void)dword_count;
    return nullptr;
  }

  bool IssueDraw(rex::graphics::xenos::PrimitiveType prim_type, uint32_t index_count,
                 IndexBufferInfo* index_buffer_info,
                 bool major_mode_explicit) override {
    (void)prim_type;
    (void)index_count;
    (void)index_buffer_info;
    (void)major_mode_explicit;
    return true;
  }

  bool IssueCopy() override { return true; }
};

// The three GraphicsSystem pure virtuals, read from graphics_system.h:
//   :53   std::string name() const
//   :98   void CreateProvider(bool with_presentation)
//   :100  std::unique_ptr<CommandProcessor> CreateCommandProcessor()
//
// CreateCommandProcessor returns a REAL object on purpose. graphics_system.cpp
// :133-134 does
//     command_processor_ = CreateCommandProcessor();
//     if (!command_processor_->Initialize()) {      // no null check
// so a nullptr-returning factory is not a stub, it is a crash the first time
// SetupGuestGpu runs.  Upstream's own switch backend returns nullptr there
// (:39-44), which is why it can never be inherited as-is.
class ProbeGraphicsSystem final : public rex::graphics::GraphicsSystem {
 public:
  ProbeGraphicsSystem() = default;
  ~ProbeGraphicsSystem() override = default;

  std::string name() const override { return "probe"; }
  void CreateProvider(bool with_presentation) override { (void)with_presentation; }

  std::unique_ptr<rex::graphics::CommandProcessor> CreateCommandProcessor() override {
    return std::make_unique<ProbeCommandProcessor>(this, nullptr);
  }
};

}  // namespace probe

// One translation-unit instantiation, so nothing is optimised away and every
// virtual and every template instantiation is actually emitted.
extern "C" int fh1_graphics_probe(void* fd, void* ks) {
  static_assert(sizeof(probe::ProbeGraphicsSystem) > 0, "class must be complete");
  static_assert(sizeof(probe::ProbeCommandProcessor) > 0, "class must be complete");
  (void)fd;
  (void)ks;
  return 0;
}
