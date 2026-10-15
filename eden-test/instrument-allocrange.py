#!/usr/bin/env python3
"""instrument-allocrange.py -- dump the four values that decide whether
BaseHeap::AllocRange collapses to "invalid requested range".

xthread.cpp is NOT rebuildable (its prebuilt object does not match the source
tree and recompiling loses three symbols), so the observation point moves to
xmemory.cpp, which IS in the rebuild set and which prints the error itself.

xmemory.cpp does:
    low  = max(heap_base_, align(low,  alignment));
    high = min(heap_base_ + heap_size_ - 1, align(high, alignment));
    if (high < low) -> "BaseHeap::Alloc invalid requested range"

Same discipline as the other patchers: insert only, never assign over a line.
"""
import re
import sys

PATH = (r"E:\AI\FH1_SWITCH\.local\pinyon-shift\.local\rexglue"
        r"\src\system\xmemory.cpp")

FILE_HOOK = [
    "#ifdef FH1_SETUP_MARKS",
    "// File scope on purpose: a linkage specification is only legal at",
    "// namespace scope, not inside a function body.",
    "#include <cstdio>",
    'extern "C" void fh1_setup_trace(const char*);',
    "// Variadic, and it formats into a local buffer: the hook itself takes a",
    "// single const char*, so a plain #define XM_MSG(x) would reject a call with",
    "// the eleven arguments this dump needs.",
    "#define XM_MSG(...)                                            \\",
    "  do {                                                         \\",
    "    char xm_b_[256];                                           \\",
    "    std::snprintf(xm_b_, sizeof(xm_b_), __VA_ARGS__);           \\",
    "    fh1_setup_trace(xm_b_);                                    \\",
    "  } while (0)",
    "#else",
    "#define XM_MSG(...) ((void)0)",
    "#endif",
    "",
]


def main():
    with open(PATH, "r", encoding="utf-8", newline="") as f:
        text = f.read()
    if "\r\n" in text:
        text = text.replace("\r\n", "\n")
    lines = text.split("\n")

    if any("FH1_SETUP_MARKS" in l for l in lines):
        print("  already instrumented -- nothing to do")
        return 0

    # Insert into GLOBAL scope, before the first `namespace` in the file. This
    # TU opens rex::memory through a different spelling than the one anchored
    # earlier, so a hook placed at `namespace rex::memory {` did not cover
    # BaseHeap::AllocRange and XM came out undeclared.
    ns = next((i for i, l in enumerate(lines) if re.match(r"^namespace ", l)), None)
    if ns is None:
        print("FAIL: no namespace line found")
        return 1
    lines[ns:ns] = FILE_HOOK
    print(f"1) file-scope hook before line {ns + 1}")

    fn = next((i for i, l in enumerate(lines)
               if re.match(r"^bool BaseHeap::AllocRange", l)), None)
    if fn is None:
        print("  FAIL: BaseHeap::AllocRange not found")
        return 1
    print(f"2) AllocRange starts at line {fn + 1}")

    # The three lines that decide the outcome.
    clamp_low = next((i for i in range(fn, fn + 30)
                      if "low_address = std::max" in lines[i]), None)
    clamp_high = next((i for i in range(fn, fn + 30)
                       if "high_address = std::min" in lines[i]), None)
    check = next((i for i in range(fn, fn + 30)
                  if re.search(r"if \(high_address < low_address\)", lines[i])), None)
    if None in (clamp_low, clamp_high, check):
        print(f"  FAIL: anchors low={clamp_low} high={clamp_high} check={check}")
        return 1

    pad = " " * (len(lines[clamp_low]) - len(lines[clamp_low].lstrip()))
    # Save the raw request before the clamps overwrite it, so the trace shows both
    # what was asked for and what survived the clamp.
    pre = [
        (clamp_low, pad + 'const uint32_t ar_in_low = low_address, ar_in_high = high_address;'),
    ]
    block = [
        (check, pad + 'XM_MSG("AR collapse? heap_base=0x%08X heap_size=0x%X page_size=0x%X '
                      'pages=%zu | asked low=0x%08X high=0x%08X size=0x%X align=0x%X '
                      '-> clamped low=0x%08X high=0x%08X",'),
        (check, pad + '     (unsigned)heap_base_, (unsigned)heap_size_, '
                      '(unsigned)page_size_, page_table_.size(),'),
        (check, pad + '     (unsigned)ar_in_low, (unsigned)ar_in_high, '
                      '(unsigned)size, (unsigned)alignment,'),
        (check, pad + '     (unsigned)low_address, (unsigned)high_address);'),
    ]

    # Group by index, then insert groups from the back. Within a group the lines
    # are inserted in REVERSE source order, because each Insert at a fixed index
    # pushes the previous one down -- so walking the group backwards lands it in
    # the order the source expects.
    groups = {}
    for idx, msg in pre + block:
        groups.setdefault(idx, []).append(msg)
    for idx in sorted(groups, reverse=True):
        for msg in reversed(groups[idx]):
            lines.insert(idx, msg)
        print(f"   {len(groups[idx])} marker line(s) at index {idx}")

    with open(PATH, "w", encoding="utf-8", newline="") as f:
        f.write("\n".join(lines))

    print("3) read back:")
    for i in range(fn - 2, min(fn + 34, len(lines))):
        print(f"   {i + 1:5}: {lines[i].rstrip()}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
