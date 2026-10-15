#!/bin/bash
# Which strings does the macro-off build actually carry?
# Asked because the generalised verifier reported "macro-off build carries 1
# census string", and the rule here is to look rather than assume: the previous
# version of that script had a documented false positive where the object's own
# filename in .strtab matched the check.
set -u
O=/work/out/fh1-trace
for f in vsym-off.o vsym-on.o; do
  echo "=== $f ==="
  strings "$O/$f" 2>/dev/null | grep -E 'sdmc:/fh1_|WAITER-SEARCH|waiter_search' | sed 's/^/    /' | head -20
  echo "    (total strings: $(strings "$O/$f" 2>/dev/null | wc -l))"
done
