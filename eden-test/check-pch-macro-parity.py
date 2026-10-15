#!/usr/bin/env python3
"""
Confirm the three generated PCHs agree on the non-Apple DEFINE_REX_FUNC.

Context: the main title's PCH carried a hand-written fix for a bug where GCC
silently drops __attribute__((alias)) on a declaration, so the bare `sub_*`
symbol was never emitted and every reference to it was undefined at link time.
The codegen template (resources/templates/codegen/pch_h.inja) has the fix, but
the two facade PCHs had been generated before that fix landed and still carried
the broken alias form.

A bare `sub_*` name is what stage/kHostTable_<module>.cpp references, so the
facade host tables cannot link until the facade PCHs emit the weak forwarder.

Usage: python check-pch-macro-parity.py [pch-dir ...]
"""
import hashlib
import re
import sys
from pathlib import Path

DEFAULT_ROOT = Path(r"E:\AI\FH1_SWITCH\.local\pinyon-shift\.local\generated")
TEMPLATE = Path(
    r"E:\AI\FH1_SWITCH\.local\pinyon-shift\.local\rexglue"
    r"\resources\templates\codegen\pch_h.inja"
)
MODULES = ["default", "xmedia", "speech"]

# The non-Apple branch: from '#else' up to the matching '#endif' of the
# __APPLE__ conditional, inside the DEFINE_REX_FUNC guard.
BLOCK_RE = re.compile(
    r"#else\n(?P<body>(?:(?!#endif).)*?)\n#endif\n#endif", re.DOTALL
)


def extract_block(text: str, label: str) -> str:
    m = BLOCK_RE.search(text)
    if not m:
        raise SystemExit(f"{label}: could not locate the non-Apple DEFINE_REX_FUNC branch")
    # Strip comment lines so a stale comment cannot mask a real difference.
    body = "\n".join(
        line for line in m.group("body").splitlines()
        if not line.lstrip().startswith("//")
    )
    return body.strip()


def main() -> int:
    roots = [Path(a) for a in sys.argv[1:]] or [DEFAULT_ROOT]
    blocks = {}
    for mod in MODULES:
        p = roots[0] / mod / "pinyon_shift_pch.h"
        if not p.exists():
            print(f"{mod:8} MISSING {p}")
            return 1
        text = p.read_text(encoding="utf-8", errors="replace")
        blocks[mod] = extract_block(text, mod)
        h = hashlib.sha256(blocks[mod].encode()).hexdigest()[:12]
        emits_bare_fwd = "return __imp__##name(ctx, base);" in blocks[mod]
        uses_broken_alias = '__attribute__((alias(' in blocks[mod]
        print(f"{mod:8} sha={h}  bare_forwarder={emits_bare_fwd}  broken_alias={uses_broken_alias}")

    if TEMPLATE.exists():
        tpl = extract_block(TEMPLATE.read_text(encoding="utf-8", errors="replace"), "template")
        h = hashlib.sha256(tpl.encode()).hexdigest()[:12]
        print(f"{'template':8} sha={h}  (rexglue codegen resource, source of truth)")
        blocks["template"] = tpl

    uniq = {}
    for k, v in blocks.items():
        uniq.setdefault(hashlib.sha256(v.encode()).hexdigest()[:12], []).append(k)

    print("")
    if len(uniq) == 1:
        print("PARITY OK - all non-Apple DEFINE_REX_FUNC branches are byte-identical")
        return 0
    print("PARITY MISMATCH:")
    for sha, names in uniq.items():
        print(f"  sha={sha}: {', '.join(names)}")
    print("")
    print("--- the differing block(s) ---")
    first = next(iter(blocks.values()))
    for k, v in blocks.items():
        if v == first:
            continue
        print(f"### {k} ###")
        print(v)
        print("")
    return 1


if __name__ == "__main__":
    sys.exit(main())
