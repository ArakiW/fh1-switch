#!/bin/sh
# Full guest rebuild, required because pinyon_shift_pch.h changed: the two PCH hooks
# (FH1_SWEEP's low-address window and the REX_LOAD_U8 hook) live in a header every one
# of the 236 recomp TUs includes, and compile_one() always re-runs the compiler, so
# this is a genuine full rebuild rather than a no-op that "succeeded".
set -u
exec bash /work/.local/pinyon-shift/.local/generated/build-all-aarch64.sh "$@"
