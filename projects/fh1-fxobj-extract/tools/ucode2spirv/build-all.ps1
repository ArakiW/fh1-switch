# SPDX-License-Identifier: BSD-3-Clause
# build-all.ps1 - M3-C end-to-end pipeline in one command.
#
# Runs the four stages of the FH1 shader pipeline via docker invocations:
#   1. ucode  -> SPIR-V       (fh1-rexglue-host:latest with ucode2spirv)
#   2. SPIR-V -> GLSL ES 3.10 (same image, with SPIRV-Cross vulkan-sdk-1.4.321.0)
#   3. GLSL post-processor    (same image, python3)
#   4. GLSL    -> .dksh        (ac-switch-builder:latest with UAM)
#
# Usage (from FH1_SWITCH root):
#   .\projects\fh1-fxobj-extract\tools\ucode2spirv\build-all.ps1
#
# Env overrides:
#   $env:WORKSPACE = '/work'        (default, docker -v path)
#   $env:FH1_REX_IMAGE = 'fh1-rexglue-host:latest'
#   $env:ACSB_IMAGE = 'ac-switch-builder:latest'
#   $env:SPIRV_CROSS_BRANCH = 'vulkan-sdk-1.4.321.0'

$ErrorActionPreference = 'Stop'

$WORKSPACE = if ($env:WORKSPACE) { $env:WORKSPACE } else { 'E:\AI\FH1_SWITCH' }
$FH1_REX_IMAGE = if ($env:FH1_REX_IMAGE) { $env:FH1_REX_IMAGE } else { 'fh1-rexglue-host:latest' }
$ACSB_IMAGE = if ($env:ACSB_IMAGE) { $env:ACSB_IMAGE } else { 'ac-switch-builder:latest' }
$SPIRV_CROSS_BRANCH = if ($env:SPIRV_CROSS_BRANCH) { $env:SPIRV_CROSS_BRANCH } else { 'vulkan-sdk-1.4.321.0' }

function Run-Stage([int]$n, [string]$title, [string]$image, [string]$cmd, [int[]]$AcceptableExitCodes = @(0)) {
  Write-Host ""
  Write-Host "==== Stage $n`: $title ===="
  Write-Host "  image : $image"
  Write-Host "  work  : $WORKSPACE -> ${WORKSPACE}:/work"
  Write-Host "  cmd   : $cmd"
  & docker run --rm -v "${WORKSPACE}:/work" $image bash -c $cmd
  $ec = $LASTEXITCODE
  if ($AcceptableExitCodes -notcontains $ec) {
    Write-Host "  FAIL exit=$ec (acceptable: $($AcceptableExitCodes -join ','))" -ForegroundColor Red
    exit $ec
  } elseif ($ec -ne 0) {
    Write-Host "  ok with non-zero exit=$ec (partial failures expected)" -ForegroundColor Yellow
  }
}

$UC2S_BIN = "/work/projects/fh1-fxobj-extract/tools/ucode2spirv/out-build/ucode2spirv"

# Stage 1
Run-Stage 1 "ucode -> SPIR-V" $FH1_REX_IMAGE @"
cd /work/projects/fh1-fxobj-extract &&
  test -x $UC2S_BIN || { echo 'ucode2spirv not built yet; run build-in-docker.sh first'; exit 2; }
./tools/ucode2spirv/out-build/ucode2spirv ./ucode ./spirv
"@ @(0, 1)

# Stage 2
Run-Stage 2 "SPIR-V -> GLSL ES 3.10 (SPIRV-Cross $SPIRV_CROSS_BRANCH)" $FH1_REX_IMAGE @"
cd /work/projects/fh1-fxobj-extract &&
  if [ ! -x /tmp/SPIRV-Cross/build/spirv-cross ]; then
    echo 'SPIRV-Cross not in image; one-time setup...'
    cd /tmp &&
    [ -d SPIRV-Cross ] || git clone --depth=1 --branch='$SPIRV_CROSS_BRANCH' \
      https://github.com/KhronosGroup/SPIRV-Cross.git
    cd SPIRV-Cross &&
    cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release &&
    cmake --build build -j 4
  fi
  cd /work/projects/fh1-fxobj-extract &&
  ./tools/ucode2spirv/spirv-to-glsl.sh ./spirv ./glsl
"@

# Stage 3
Run-Stage 3 "post-process GLSL for Switch deko3d" $FH1_REX_IMAGE @"
cd /work/projects/fh1-fxobj-extract &&
  python3 ./tools/ucode2spirv/glsl-postproc.py ./glsl
"@

# Stage 4
Run-Stage 4 "GLSL -> .dksh via UAM" $ACSB_IMAGE @"
cd /work/projects/fh1-fxobj-extract &&
  bash ./tools/ucode2spirv/glsl-to-dksh.sh ./glsl ./dksh
"@ @(0, 1)

# Summary
Write-Host ""
Write-Host "==== SUMMARY: M3-C end-to-end ===="
$ucodeCount = (Get-ChildItem -Recurse -LiteralPath 'E:\AI\FH1_SWITCH\projects\fh1-fxobj-extract\ucode' -Filter '*.ucode.bin' -ErrorAction SilentlyContinue | Measure-Object).Count
$spvCount = (Get-ChildItem -Recurse -LiteralPath 'E:\AI\FH1_SWITCH\projects\fh1-fxobj-extract\spirv' -Filter '*.spv' -ErrorAction SilentlyContinue | Measure-Object).Count
$glslCount = (Get-ChildItem -Recurse -LiteralPath 'E:\AI\FH1_SWITCH\projects\fh1-fxobj-extract\glsl' -Filter '*.glsl' -ErrorAction SilentlyContinue | Measure-Object).Count
$dkshCount = (Get-ChildItem -Recurse -LiteralPath 'E:\AI\FH1_SWITCH\projects\fh1-fxobj-extract\dksh' -Filter '*.dksh' -ErrorAction SilentlyContinue | Measure-Object).Count

function Pct([int]$a, [int]$b) {
  if ($b -gt 0) { '{0:0.0}%' -f (100.0 * $a / $b) } else { 'n/a' }
}

"{0,-12} {1,6}" -f 'ucode',  $ucodeCount
"{0,-12} {1,6}  ({2})" -f 'spirv',  $spvCount,  (Pct $spvCount $ucodeCount)
"{0,-12} {1,6}  ({2})" -f 'glsl',   $glslCount, (Pct $glslCount $ucodeCount)
"{0,-12} {1,6}  ({2})" -f 'dksh',   $dkshCount, (Pct $dkshCount $ucodeCount)
Write-Host ""
Write-Host "Outputs:"
Write-Host "  spirv/translation_summary.json  (Sub-task A failures)"
Write-Host "  glsl/spirv_cross_failures.tsv   (Sub-task B step-1 failures)"
Write-Host "  dksh/uam_failures.tsv           (Sub-task B step-2 failures)"