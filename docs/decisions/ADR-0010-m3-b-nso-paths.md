# ADR-0010: M3-B deko3d backend plugin `.nso` delivery path

## Status

ACCEPTED 2026-09-17 (Chief, in-session). Supersedes an earlier draft
that incorrectly concluded the `.nso` path was blocked.

## Context

`projects/m3-deko3d-backend-skeleton/` is the GPU plugin factory
entry that ReXGlue's host will load via
`rex::system::LoadGpuPlugin("deko3d")` on Switch. The plugin ABI is
`GpuCreateFn` returning a pointer to `IGraphicsSystem` (see
`include/rex/system/gpu_plugin.h`). On Switch, that pointer is
resolved by the kernel loading a `.nso` (NSO = Switch Shared Object)
from sd card via `nsloader` and dlopen-style.

## Final result

`m3-deko3d-backend-skeleton.nso` **IS produced successfully** with
**3 PT_LOAD program headers** (text + rodata + data) and a valid NSO0
magic header. No special linker flags beyond `-shared -T switch.ld`
are needed.

**Build outputs** (verified after `make -j$(nproc)` from `build.sh`):

| File | Size | Description |
|---|---|---|
| `m3-deko3d-backend-skeleton.elf` | 403448 B (404 KB) | Switch aarch64 shared object (DYN), 4 program headers (3 PT_LOAD + 1 PT_DYNAMIC) |
| `m3-deko3d-backend-skeleton.nso` | 45353 B (45 KB) | NSO-packaged version of the .elf, ready for Switch kernel `nsloader` |

**NSO ELF segment layout** (from `aarch64-none-elf-readelf -l`):

```
Program Headers:
  LOAD 0x0000000000010000  R E  <- .text + .init + .plt + .fini
  LOAD 0x000000000001b000  R    <- .rela.dyn + .hash + .dynsym + .dynstr + .rodata + .tls.align + .gcc_except_table + .eh_frame
  LOAD 0x0000000000025000  RW   <- .init_array + .fini_array + .data.rel.ro + .dynamic + .got + .got.plt + .data + .bss
  DYNAMIC ...
```

This is the canonical NSO layout: separate PT_LOAD for text (R E),
rodata (R), and data (RW). `elf2nso` (devkitPro
`/opt/devkitpro/tools/bin/elf2nso`) accepts the .elf and produces a
45 KB NSO with NSO0 magic header.

## Why the earlier confusion

When first investigating NSO production, I ran manual `ld` commands
that included `--whole-archive /opt/devkitpro/libnx/lib/libnx.a`. This
**always** fails with `R_AARCH64_ADR_PREL_LO21 relocation... can not
be used when making a shared object; recompile with -fPIC` because
libnx's `switch_crt0.o` and `exception.o` are non-PIC (they're meant
for executable linkage only).

I incorrectly concluded from these tests that **NSO production requires
libnx**, which made the path appear impossible. In reality:

1. **The skeleton does NOT link libnx.** `LIBS = -ldeko3d -lm` only.
2. **The plugin is a pure deko3d user** — it doesn't need switch_crt0
   or exception.o because it's loaded via dlopen, not as a process
   entry point. Its only "runtime" is libdeko3d's `dkDeviceMaker` and
   a small allocation.
3. **`-shared` works** because we have no PIC-violating input objects.

So the actual Makefile LDFLAGS are simply:

```
LDFLAGS = -shared -g $(ARCH) -Wl,-e,0 \
          -Wl,-T,$(DEVKITPRO)/libnx/switch.ld \
          -Wl,-Map,$(TOPDIR)/build/$(TARGET).map
```

`switch.ld` defines 3 PHDRs (`code`, `rodata`, `data`) and the linker
properly emits 3 separate PT_LOAD segments from those PHDRs because
they're non-adjacent in the linker script's address layout (`. = ALIGN(0x1000)`
between sections).

## Why I tried the failed approaches first

In chronological order:

1. `-Wl,--no-rosegment`: I had this **backwards** in my head. `--no-rosegment`
   is for executables (and forces ro+rx merging); for shared libraries
   the default is already non-merged. This flag has no effect on our
   setup.
2. `-Wl,-z,nseparate-code`: same — meant for executables.
3. `-Wl,-z,separate-code`: same — meant for executables.
4. `--whole-archive libnx.a`: this is what always failed but it was
   the **wrong test** — we don't link libnx in the real Makefile.

The **correct** test was just running the actual Makefile and reading
the .elf. Which is what the regression test ended up doing.

## What's still BLOCKED for M3-B

Even though `.nso` is now produced, **M3-B v1 (real plugin integration)
is still BLOCKED on**:

- **ReXGlue host binary that dlopens the .nso**. Without an actual
  host (M5+, blocked by M1-B / FH1 USA dump), we cannot test the
  full plugin load → `rex_gpu_create` → `IGraphicsSystem` lifecycle.
- The `.nso` is otherwise structurally valid for Switch kernel
  loading.

## Lessons

1. **Trust the actual Makefile output.** When debugging link issues,
  read `readelf -l` on the output of the actual build pipeline rather
  than guessing from manual ld experiments.
2. **`-shared` and libnx are mutually exclusive** in the libnx4
  toolchain. Skeleton-style libraries (no `_start`, no exception
  table) are fine with `-shared`; executables and libnx-linked code
  are not.
3. **`switch.ld` is designed to produce 3 PT_LOAD segments out of the
  box.** Don't add flags that try to "force" what the linker script
  already does.

## Future work

1. (M5+) Wire the skeleton into the ReXGlue host: build the host as a
   Switch binary, place `m3-deko3d-backend-skeleton.nso` on the sd
   card, verify `rex::system::LoadGpuPlugin("deko3d")` loads it and
   creates the deko3d device on a real Switch / Eden HBL.
2. (Optional) Extend the skeleton's `rex_gpu_create` to also bind
   a framebuffer and clear — like `m3-deko3d-clear-demo` but in
   plugin form. Trivial port of the clear-demo's C++ into the
   skeleton's factory.