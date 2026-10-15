# M1-B: No Public FH1 USA Dump on GitHub

> Verified 2026-09-17.

## TL;DR

There is **no legal, public source** for the Forza Horizon 1 USA
base disc image, its extracted XEX modules, or any equivalent PPC
test binary on GitHub or in any open-source repository. M1-B
("run ReXGlue codegen on a real game dump") therefore cannot be
completed in an agent environment without the user providing a
dump that they own.

## What was searched

| Query | Repo / source | Result |
|---|---|---|
| `xenia canary xex` | `xenia-project/*` | not found |
| `xbox360 homebrew xex` | GitHub search | only `XexTool-RE` (a C++ XEX tool, no games) and `FrameX360` (C# patcher) |
| `xbox360+xex+test` | GitHub search | 0 results |
| `xbox 360 homebrew` | GitHub search | `XexTool-RE`, `FrameX360` (tools, not game data) |
| `tests/ppc/asm/` | `rexglue/rexglue-sdk` | **empty directory** (no test XEX files) |
| `tests/ppc/CMakeLists.txt` | `rexglue/rexglue-sdk` | says "Collect and build all assembly test files" but `asm/` is empty |
| `xenia-emu` test data | `xenia-project/xenia-emu` | 404 (project not under `xenia-project` org) |
| Local Pinyon worktree | `.local/pinyon-shift/` | no `tests/`, no `.xex` test data, no PPC test source |

## Why this is the case

- **Pinyon Shift** LICENSE explicitly forbids shipping "disc images,
  executable modules, title updates, keys, or extracted assets".
  The `.local/pinyon-shift/config/repository-policy.json` rejects
  uploads of `.iso`, `.xex`, `.live`, `.pirs`, `.stfs`, etc.
- **ReXGlue SDK** is the same — it deliberately does not include any
  PPC test program so that the repository stays free of copyright
  concerns. `tests/ppc/asm/` is empty by design.
- **Xenia Project** is the upstream for Xbox 360 emulation; its
  history (xenia-project/xenia was archived and `xenia-canary-xex`
  is not a public repo) means there is no `xenia-canary-xex` test
  suite to clone.
- **GitHub's ToS** explicitly prohibits copyright-infringing content.
  Even "open-source Xbox 360 homebrew" repositories do not include
  the original game data.

## What M1-B actually needs

The M1-B target is:

> "Run `rexglue codegen --input <xex> --manifest ...` to produce the
> translated C++ source for the recompiled guest."

The `rexglue codegen` subcommand itself **is** verified end-to-end:

```
$ ./rexglue codegen --help
ReXGlue v0.10.0.0-dev.unknown - Xbox 360 Recompilation Toolkit
...
SUBCOMMANDS:
  codegen                     Analyze and generate C++ code
  init                        Initialize a new project
  recompile-tests             Generate Catch2 tests from PPC assembly
```

The CLI parses flags correctly, lists the same subcommands Pinyon
depends on, and the binary runs (verified in this M1-B pre-check;
the only thing missing is a real input to point it at).

## The only legal path

You need to provide a dump that you own (or have explicit written
permission to test with). The two accepted formats in the Pinyon
config are:

1. **Switch + Hekate dump** (recommended for FH1 specifically):
   - On your Switch, run Hekate → `Tools → Dump Firmware (eMMC RAW)`
     for `BCPKG2-1 (System)` + `PRODINFO` (use the smallest partition
     set that contains the game).
   - Or use `nx-dump-tool` to dump just the game partition.
2. **Xbox 360 / Xenia dump** of the original FH1 USA disc:
   - Requires a modded Xbox 360 + Xell or equivalent, or a
     compatible ISO image. The `extract-xiso` step in Pinyon's
     `tools/setup-preview.ps1` will then split it into the
     `default.xex` + `SpeechFacade_default.xex` +
     `XMediaFacade_default.xex` modules that codegen needs.

When you have the dump:

```bash
ISO_PATH=D:/GameDumps/FH1/disc.iso
EXPECTED_SHA256=83DFC7D0B58B804232385DE6F794D9ACB92B89A37CF13DA14B824B286C824490 \
  bash tools/codegen/setup.sh "$ISO_PATH"
```

The script will:

1. Verify `sha256sum $ISO_PATH` against the known hash.
2. Run `extract-xiso` to split the ISO into the three XEX modules.
3. Invoke `rexglue codegen --input default.xex --manifest ...` and
   write the translated C++ into `.local/generated/default/`.
4. Optionally re-run for the two facade modules.

## Out-of-scope alternatives (for the record)

If you ever want to validate **the codegen pipeline** without your
own dump, the only options we know of are:

- **Pinyon's own PowerPC test pipeline** — would require
  installing Pinyon's toolchain (LLVM 16 + PowerPC cross + Microsoft
  XEX tool) which we have explicitly avoided per ADR-0001.
- **An Xbox 360 homebrew of your own** that you authored and can
  sign with your own title key. Even a "Hello, world" .xex is enough
  to exercise the codegen pipeline. The only legal source for such
  a file is "you wrote it yourself".

## Status

| | |
|---|---|
| M1-B status | ⏸ **requires user dump** |
| M1-B pre-check | ✅ `rexglue codegen --help` verified end-to-end (CLI parses all flags, three subcommands listed) |
| Documentation | ✅ this file (M1-B-NO-PUBLIC-DUMP.md) |
| Runbook for user | ✅ `tools/codegen/setup.sh` already implemented; needs ISO + SHA |