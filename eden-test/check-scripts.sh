#!/bin/bash
# Syntax-check the three build scripts after editing them.
#
# Written as a file because an inline `docker run ... bash -c 'for f in ...'`
# gets its quotes eaten by PowerShell, and a script that cannot be run is worse
# than no check: it reads as "the scripts were checked".
set -u
rc=0
for f in \
  /work/.local/pinyon-shift/.local/generated/ladder/link-trace.sh \
  /work/eden-test/build-verify.sh \
  /work/eden-test/full-build.sh \
  /work/eden-test/syntax-check-one.sh \
  /work/eden-test/verify-census-symbols.sh \
  /work/eden-test/show-vsym-strings.sh \
  /work/eden-test/show-census-strings.sh \
  /work/eden-test/probe-deko3d-syms.sh \
  /work/eden-test/probe-nv-header.sh \
  /work/eden-test/which-cs-code.sh \
  /work/eden-test/which-xmsg-code.sh ; do
  case "$f" in
    *.ps1) continue ;;   # not a shell script
  esac
  if [ ! -f "$f" ]; then
    echo "  MISSING $f"
    rc=1
  elif bash -n "$f"; then
    echo "  OK   $f"
  else
    echo "  FAIL $f"
    rc=1
  fi
done
echo "scripts rc=$rc"
exit $rc
