#!/bin/sh
# Rebuild the client with the fh1_str_probe pointer/value fix.
# Runs the normal build-verify.sh; the only source change is in
# fh1_switch_main_extdata.cpp, which is one of the 26 TUs it compiles.
set -u
exec bash /work/eden-test/build-verify.sh "$@"
