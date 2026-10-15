#!/usr/bin/env python3
"""instrument-xthread.py -- add FH1_SETUP_MARKS checkpoints to
XThread::AllocateStack, and dump the four values that decide whether
BaseHeap::AllocRange's request collapses.

Why these values: xmemory.cpp does
    low  = max(heap_base_, align(low,  alignment));
    high = min(heap_base_ + heap_size_ - 1, align(high, alignment));
    if (high < low) -> "BaseHeap::Alloc invalid requested range"
so the failure is entirely determined by the heap's base/size and the caller's
low/high/alignment.  Print all of them; do not reason about it.

Same discipline as instrument-kernel-state.py: re-derive the function end after
the lambda insert, then INSERT markers from the back.  Markers are inserted,
never assigned -- assigning over a line silently deleted code last time.

All patterns are whitespace-insensitive: this SDK is 2-space indented, and
hardcoding 4 spaces made every anchor miss silently.
"""
import re
import sys

PATH = (r"E:\AI\FH1_SWITCH\.local\pinyon-shift\.local\rexglue"
        r"\src\system\xthread.cpp")

FILE_HOOK = [
    "#ifdef FH1_SETUP_MARKS",
    "// File scope on purpose: a linkage specification is only legal at",
    "// namespace scope, not inside a function body.",
    'extern "C" void fh1_setup_trace(const char*);',
    "#define XT_MSG(x) fh1_setup_trace(x)",
    "#else",
    "#define XT_MSG(x) ((void)0)",
    "#endif",
    "",
]

LAMBDA = [
    "#ifdef FH1_SETUP_MARKS",
    "  char xt_b[256];",
    "  auto xt = [&](const char* fmt, auto... args) {",
    "    const int n = std::snprintf(xt_b, sizeof(xt_b), fmt, args...);",
    "    if (n > 0) XT_MSG(xt_b);",
    "  };",
    "#else",
    "  auto xt = [](const char*, auto...) {};",
    "#endif",
]

ALLOC_RE = re.compile(r"^\s*if \(!heap->AllocRange\(kStackAddressRangeBegin")
STACK_RE = re.compile(r"^\s*stack_alloc_base_ = address;")


def find_fn_end(lines, start):
    depth = 0
    for i in range(start, len(lines)):
        depth += lines[i].count("{") - lines[i].count("}")
        if depth == 0 and i > start:
            return i
    return None


def main():
    with open(PATH, "r", encoding="utf-8", newline="") as f:
        text = f.read()
    if "\r\n" in text:
        text = text.replace("\r\n", "\n")
    lines = text.split("\n")

    if any("FH1_SETUP_MARKS" in l for l in lines):
        print("  already instrumented -- nothing to do")
        return 0

    ns = next((i for i, l in enumerate(lines)
               if re.match(r"^namespace rex::system \{", l)), None)
    if ns is None:
        print("  FAIL: namespace rex::system not found")
        return 1
    lines[ns:ns] = FILE_HOOK
    print(f"1) file-scope hook before line {ns + 1}")

    fn = next((i for i, l in enumerate(lines)
               if re.match(r"^bool XThread::AllocateStack", l)), None)
    if fn is None:
        print("  FAIL: XThread::AllocateStack not found")
        return 1
    print(f"2) AllocateStack starts at line {fn + 1}")

    lines[fn + 1:fn + 1] = LAMBDA
    print(f"3) xt lambda at line {fn + 2}")

    end = find_fn_end(lines, fn)
    if end is None:
        print("  FAIL: function end not found")
        return 1
    print(f"4) function spans {fn + 1}..{end + 1}")

    alloc = next((i for i in range(fn, end + 1) if ALLOC_RE.search(lines[i])), None)
    stack = next((i for i in range(fn, end + 1) if STACK_RE.search(lines[i])), None)
    if alloc is None or stack is None:
        print(f"  FAIL: anchors alloc={alloc} stack={stack}")
        return 1

    # Indentation-insensitive anchors, and the emitted lines sit in the same
    # relative position the code they precede already occupies.
    pad = " " * (len(lines[alloc]) - len(lines[alloc].lstrip()))
    inner = pad + "  "

    block = [
        alloc + 1,  # the continuation lines of the AllocRange call come first
        "",
    ]
    inserts = [
        (alloc, pad + 'xt("XT 1 AllocateStack size=0x%X actual=0x%X align=0x%X '
                      'heap_size=0x%X heap_page=0x%X total_pages=%u unreserved=%u",'
                      ' (unsigned)size, (unsigned)actual_size, (unsigned)alignment,'
                      ' heap->heap_size(), (unsigned)heap->page_size(),'
                      ' heap->total_page_count(), heap->unreserved_page_count());'),
        (alloc, pad + 'xt("XT 2 AllocRange request low=0x%08X high=0x%08X",'
                      ' kStackAddressRangeBegin, kStackAddressRangeEnd);'),
        (stack, pad + 'xt("XT 4 AllocRange ok, stack address=0x%08X", address);'),
    ]
    # No "failed" marker: it would have to sit inside the if-body to be honest,
    # and the absence of XT 4 already says it failed.

    for idx, msg in sorted(inserts, key=lambda t: t[0], reverse=True):
        lines.insert(idx, msg)
        print(f"   marker before line {idx + 1}")

    with open(PATH, "w", encoding="utf-8", newline="") as f:
        f.write("\n".join(lines))

    print("5) read back:")
    for i in range(fn, min(end + 1, len(lines))):
        if "xt(" in lines[i] or "AllocRange" in lines[i] or "stack_alloc_base_ = address" in lines[i]:
            print(f"   {i + 1:5}: {lines[i].rstrip()}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
