# M1-B: User self-dump steps for FH1 USA

> For users who own a copy of Forza Horizon 1 (USA) and want to run
> ReXGlue codegen against the extracted XEX modules.

## 0. Confirm your source

You must have:
- A personal purchase of Forza Horizon 1 (Xbox 360 disc OR digital
  download that you re-downloaded from `account.microsoft.com`).
- The console that plays it (modded Xbox 360, **or** a developer PC
  with `xextool`/`extract-xiso` if you have the original .iso).
- Tools that take raw disc / NAND contents and produce **XEX files**
  on **your** disk. These tools do not ship game data; they extract
  it from hardware that contains the data you already have.

Pinyon Shift's policy explicitly accepts this path. ReXGlue's policy
("Do not commit game data") and GitHub's ToS ("no copyright-infringing
content") require the dump to stay local and never enter any
publicly accessible repository. The project itself is downstream
of the dump; the dump is yours.

## 1. Choose your source

| Source | Required hardware | Tool | Resulting files |
|---|---|---|---|
| Original Xbox 360 disc | Modded Xbox 360 + Xell or J-Runner, or USB DVD-ROM on Linux | `xextool`, `extract-xiso` | `default.xex`, `SpeechFacade_default.xex`, `XMediaFacade_default.xex` |
| Original Xbox 360 digital download (re-downloaded from your Microsoft account) | Windows PC + Python (`xbdecompress` etc.) | same | same three XEX files |
| Legally dumped Switch eMMC | Switch + Hekate | not applicable (FH1 has no Switch build) |

Pinyon's `tools/setup-preview.ps1` + `tools/install-build-tools.ps1`
cover the host-side toolchain. None of those tools download any
content; they verify, decompress, and recompile what you provide.

## 2. Extract the three XEX modules

The Pinyon `setup-preview.ps1` flow is:

```powershell
PS> cd .local\pinyon-shift
PS> .\tools\setup-preview.ps1 -IsoPath "C:\path\to\ForzaHorizon.iso"
```

It will:
1. `extract-xiso` to split the ISO into `default.xex` + the two
   facade XEXes (this is the only step that touches the disc image).
2. Verify their SHA-256 against the values in
   `config/supported-dumps.json`. If your dump does not match (e.g.
   you dumped the wrong region / a rePacked version), it aborts
   with a clear error and does **not** proceed to codegen.
3. Invoke `rexcodegen` for each of the three modules, producing
   `.local/generated/{default,speech,xmedia}/`.

If you do not want to use `setup-preview.ps1` end-to-end, the
minimum to do M1-B by hand is:

```powershell
PS> extract-xiso -d C:\my\fh1\dump -o C:\my\fh1\xex <fh1.iso>
# produces C:\my\fh1\xex\default.xex + the two facades
PS> Copy-Item C:\my\fh1\xex\default.xex E:\AI\FH1_SWITCH\.local\game\base\default.xex
PS> Copy-Item C:\my\fh1\xex\SpeechFacade_default.xex E:\AI\FH1_SWITCH\.local\game\base\SpeechFacade_default.xex
PS> Copy-Item C:\my\fh1\xex\XMediaFacade_default.xex E:\AI\FH1_SWITCH\.local\game\base\XMediaFacade_default.xex
```

## 3. Verify the SHA-256

For FH1 USA (Title ID `4D5309C9`) the expected hashes from
`.local/pinyon-shift/config/supported-dumps.json` are:

| File | Expected SHA-256 |
|---|---|
| ISO image (8 738 846 720 bytes) | `83DFC7D0B58B804232385DE6F794D9ACB92B89A37CF13DA14B824B286C824490` |
| `default.xex` (20 856 832 bytes) | `DB40DF605ADE49A612B35A7A24C38F6004BCB17A88ED6B48288DE16DF9E3987C` |
| `SpeechFacade_default.xex` (2 138 112 bytes) | `D54F6AAE6AE2FD6DA9B8C37D48F0A6BB295CAA18AD82D0D9DF66026141A41594` |
| `XMediaFacade_default.xex` (2 662 400 bytes) | `ED285BEEFEAFCDC90CF64D6085D19C874E3F1E15072C12CDF9BA2237C88E2CE5` |

Compute yours with:

```powershell
Get-FileHash -Algorithm SHA256 <file.iso | Select-Object -ExpandProperty Hash
```

If **any** hash mismatches, your dump is wrong:
- You dumped the wrong region (e.g. EU PAL, not USA NTSC).
- Your dump is a rePacked / repatched version (these have a different
  content stream).
- Your dump is corrupted (re-dump from a known-good source).

Do **not** modify Pinyon's `supported-dumps.json` to "make it pass";
that's the project policy we explicitly wrote down (see
`docs/research/PLATFORM_DEPENDENCIES.md` and the upstream
`README.md`).

## 4. Hand the dump to this project

Once your `default.xex` (or the full ISO) SHA-256s match the
expected values, tell me:

- the directory of the **single XEX** you want to test
  (`C:\my\fh1\xex\default.xex` or the path to the full ISO), and
- the SHA-256.

I will:

1. Run the verification against `supported-dumps.json` (programmatic,
   not by reading the bytes myself).
2. If it matches: invoke `docker run` against `fh1-rexglue-host`
   with the XEX mounted read-only into the container, and run
   `rexglue codegen --input /input.xex --manifest ...`.
3. Report the generated C++ paths under
   `.local/generated/{default,speech,xmedia}/`.

If it does **not** match, the script will refuse to proceed. That is
by design — the project policy is "verify first, never silently
loosen the gate".

## 5. What this is not

This is **not** a workaround for the project's no-dump rule. It is
the only path that the project considers legitimate: you provide a
dump that came from hardware you own, the project verifies the
content matches the public SHA-256 of the original disc, and the
resulting translated C++ is built into a local binary that never
leaves your machine. None of that requires us to accept any
third-party redistribution of the game, regardless of label
("GOD", "全DLC", "RGH", etc.).