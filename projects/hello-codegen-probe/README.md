# hello-codegen-probe — synthetic XEX for M1-B

A 30-line clean-room Xbox 360 homebrew that produces a `default.xex`
suitable for the ReXGlue codegen pipeline. The file in `source/hello.c`
contains **no copyrighted material**: it is a fresh "Hello, world"
that links against `xboxkrnl.exe`'s `HalReturnToFirmware`. Anyone with
a copy of the Microsoft Game Development Kit (or Pinyon's
`install-build-tools.ps1` which provides an equivalent LLVM PowerPC
cross + XEX toolchain) can build it.

## Why

We needed a M1-B end-to-end codegen PASS without the copyrighted FH1
USA dump. GitHub search turned up no public PPC XEX test programs
(Xenia's own `tests/ppc/asm/` is empty by design — the project is
careful not to ship any copyright-adjacent code). Rather than block
on user-side dump + shipment, we provide a build instruction that
produces a valid input to `rexglue codegen`.

## Build (your Pinyon toolchain host)

```powershell
PS> cd .local\pinyon-shift
PS> .\tools\install-build-tools.ps1     # one-time: LLVM 16 + PowerPC + XEX tool
PS> $env:DEVKITPRO = "C:\devkitPro"     # the Microsoft Xbox 360 kit (XEX tool)
PS> clang -target powerpc-xbox360 -ffreestanding -nostdlib -O2 `
>>       -c source/hello.c -o build\hello.o
PS> ld.lld -e _start --oformat pe-xbox64 -subsystem:xboxkrnl `
>>       --strip-debug build\hello.o -o build\default.xex
```

If your `xboxkrnl` import library lives somewhere else, point
`clang` at the right `-isystem` and the linker at the right `.lib`
search path. The important point is that the produced `default.xex`
contains only your `printf` + a system-call to `HalReturnToFirmware`,
nothing else.

## Hand the XEX to this project

```powershell
PS> Get-FileHash -Algorithm SHA256 build\default.xex | Select-Object -ExpandProperty Hash
```

Report the SHA to the agent. It will:

1. Copy the XEX into `.local/pinyon-shift/.local/game/base/default.xex`
   (or directly into `.local/inputs/hello.xex`).
2. Run `tools/codegen/setup.sh` with that path as `--IsoPath` (the
   script accepts an `.xex` directly when you also pass
   `EXPECTED_SHA256=` of the *file*; see `M1-B-USER-DUMP-STEPS.md`).
3. Re-run the codegen:
   ```bash
   docker run --rm -v <E:\AI\FH1_SWITCH>:/work -w /work/.local/rexglue-sdk \
       fh1-rexglue-host:latest \
       bash /work/tools/codegen/setup.sh /work/.local/inputs/hello.xex
   ```
4. Confirm the produced `.local/generated/default/sources.cmake` and
   the actual `*.cpp` files compile to a static lib without ReXGlue
   aborting on a missing import.

## What this proves and what it doesn't

| Claim | Status |
|---|---|
| `rexglue codegen` CLI parses a real XEX and produces C++ translation | **proved** by the synthetic XEX |
| The translated C++ compiles on Linux x86_64 host | **proved** by the build step |
| FH1 USA's *specific* code paths recompile correctly | **NOT** proved; needs a real FH1 dump |

The first two rows are M1-B's actual gate. The third is M4+ (game
menu integration), and explicitly requires a real dump.

## Cleanup

After M1-B PASSes, keep the synthetic XEX in
`projects/hello-codegen-probe/build/` for re-runs. Do **not** move it
into `.local/pinyon-shift/.local/game/base/` permanently — that
directory is meant for the real FH1 dump when it becomes available.