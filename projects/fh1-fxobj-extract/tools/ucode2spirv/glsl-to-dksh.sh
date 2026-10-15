#!/usr/bin/env bash
# SPDX-License-Identifier: BSD-3-Clause
# glsl-to-dksh.sh — compile GLSL ES 3.10 vertex/fragment shaders to .dksh
# via devkitPro UAM in aranclimited/acsdkbuilder:latest (or any image
# containing /opt/devkitpro/tools/bin/uam).
#
# Usage:
#   glsl-to-dksh.sh <glsl_dir> <dksh_dir> [--limit N] [--stage vert|frag]
#
# We run inside the docker container; the script expects to be mounted with
# -v <host>:/work so absolute paths under /work map back to the host.
set -uo pipefail

GLSL_DIR="${1:?usage}"
DKSH_DIR="${2:?usage}"
LIMIT=0
STAGE=""
for arg in "${@:3}"; do
  case "$arg" in
    --limit) LIMIT="${4:-0}"; shift 2 ;;
    --stage) STAGE="${4:-}"; shift 2 ;;
  esac
done

if [[ ! -x /opt/devkitpro/tools/bin/uam ]]; then
  echo "uam not at /opt/devkitpro/tools/bin/uam — wrong container?" >&2
  exit 3
fi

mkdir -p "$DKSH_DIR"

failures=0
ok=0
total=0

shopt -s nullglob

suffix_vert=".vert.glsl"
suffix_frag=".frag.glsl"

if [[ -n "$STAGE" ]]; then
  case "$STAGE" in
    vert) glob="$GLSL_DIR/**/*$suffix_vert" ;;
    frag) glob="$GLSL_DIR/**/*$suffix_frag" ;;
    *) echo "bad --stage"; exit 2 ;;
  esac
  shopt -u nullglob
  for glsl in $(find "$GLSL_DIR" -name "*$STAGE.glsl" | sort); do
    : # handled below
  done
fi

# Simpler: iterate both stages by default, filter by --stage.
for glsl in $(find "$GLSL_DIR" -name '*.glsl' | sort); do
  base="${glsl##*/}"
  if [[ "$base" == *"$suffix_vert" ]]; then
    stage=vert
  elif [[ "$base" == *"$suffix_frag" ]]; then
    stage=frag
  else
    continue
  fi
  if [[ -n "$STAGE" && "$STAGE" != "$stage" ]]; then
    continue
  fi
  total=$((total+1))
  if [[ "$LIMIT" != "0" && "$total" -gt "$LIMIT" ]]; then
    break
  fi

  rel="${glsl#$GLSL_DIR/}"
  out_base="${rel%.glsl}.dksh"
  out="$DKSH_DIR/$out_base"
  mkdir -p "$(dirname "$out")"

  # UAM auto-detects .dksh from the -o extension; no separate -d flag.
  err=$(/opt/devkitpro/tools/bin/uam -s "$stage" -o "$out" "$glsl" 2>&1) || true
  if [[ -s "$out" ]]; then
    ok=$((ok+1))
  else
    failures=$((failures+1))
    printf '%s\t%s\n' "$rel" "${err//$'\n'/ | }" >> "$DKSH_DIR/uam_failures.tsv"
  fi

  if (( total % 50 == 0 )); then
    echo "[$total] ok=$ok fail=$failures last=$rel" >&2
  fi
done

echo "DONE ok=$ok fail=$failures total=$total out=$DKSH_DIR" >&2