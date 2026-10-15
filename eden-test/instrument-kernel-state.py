#!/usr/bin/env python3
"""instrument-kernel-state.py -- add FH1_SETUP_MARKS checkpoints inside
KernelState::SetExecutableModule, and demote the deferred-dispatch-worker
REX_FATAL to a warning.

Why Python and not PowerShell: PowerShell's String.Replace hits every
occurrence of an anchor (which destroyed a declaration line once), and its
array-return semantics broke a line-index loop.  This does exact line edits and
prints the result so it can be read back before building.

Why the demotion: the deferred dispatch worker exists to serve Xenia's JIT /
deferred-compilation path.  This port has no JIT -- xex_module.cpp says so in
as many words ("NOTE(tomc): Backend notification not needed - no JIT in
rexglue").  Measured: XHostThread::Create() returns 0xC0000017
(STATUS_COMMITMENT_LIMIT) and the fatal handler kills the process over a
subsystem that cannot have a producer here.

Ordering matters and is the whole point of this file: replacements run first
because they change the line count, the function's closing brace is re-derived
afterwards, and markers are then INSERTED (never assigned) from the back.
"""
import re
import sys

PATH = (r"E:\AI\FH1_SWITCH\.local\pinyon-shift\.local\rexglue"
        r"\src\system\kernel_state.cpp")

FILE_HOOK = [
    "#ifdef FH1_SETUP_MARKS",
    "// File scope on purpose: a linkage specification is only legal at",
    "// namespace scope, not inside a function body.",
    'extern "C" void fh1_setup_trace(const char*);',
    "#define KS_MSG(x) fh1_setup_trace(x)",
    "#else",
    "#define KS_MSG(x) ((void)0)",
    "#endif",
    "",
]

LAMBDA = [
    "#ifdef FH1_SETUP_MARKS",
    "  char ks_b[224];",
    "  auto ks = [&](const char* fmt, auto... args) {",
    "    const int n = std::snprintf(ks_b, sizeof(ks_b), fmt, args...);",
    "    if (n > 0) KS_MSG(ks_b);",
    "  };",
    "#else",
    "  auto ks = [](const char*, auto...) {};",
    "#endif",
]

FATAL_RE = re.compile(
    r'^      REX_FATAL\("Failed to create kernel dispatch thread'
    r' \(status \{:#x\}\)", create_status\);')

FATAL_NEW = [
    '      REXSYS_WARN(',
    '                   "Deferred dispatch worker not started (status {:08X}). "',
    '                   "This backend has no JIT, so nothing will ever queue work "',
    '                   "for it; continuing without the worker.",',
    '                   create_status);',
]

# (regex, inserted text, 0 = before the match, 1 = after the match)
MARKERS = [
    (r"^  executable_module_ = std::move\(module\);",
     '  ks("KS 1 module stored");', 1),
    (r"^  auto\* pib = &globals->title_process;",
     '  ks("KS 2 globals=%p pib=%p", (const void*)globals, (const void*)pib);', 1),
    (r"^  // Setup the kernel.s XexExecutableModuleHandle field\.",
     '  ks("KS 3 stack_size=%u tls=%p", (unsigned)default_stack_size,'
     ' (const void*)tls_header);', 0),
    (r"^  // Setup the kernel.s ExLoadedImageName field",
     '  ks("KS 4 XexExecutableModuleHandle written");', 0),
    (r"^  if \(!dispatch_thread_running_\) \{",
     '  ks("KS 5 before the deferred dispatch worker, running=%d",'
     ' (int)dispatch_thread_running_);', 0),
    (r"^    dispatch_thread_->set_name",
     '    ks("KS 6a before set_name");', 0),
    (r"^    dispatch_thread_->set_name",
     '    ks("KS 6b after set_name, about to Create");', 1),
    (r"^    X_STATUS create_status = dispatch_thread_->Create\(\);",
     '    ks("KS 6c Create returned 0x%08X", (unsigned)create_status);', 1),
    (r"^\s*LoadAchievementsData\(\);",
     '  ks("KS 7 dispatch worker done, about to LoadAchievementsData");', 0),
]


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
               if re.match(r"^void KernelState::SetExecutableModule", l)), None)
    if fn is None:
        print("  FAIL: SetExecutableModule not found")
        return 1

    lines[fn + 1:fn + 1] = LAMBDA
    print(f"2) ks lambda at line {fn + 2}")

    # --- replacement first: it changes the line count ---
    hit = next((i for i in range(fn, len(lines)) if FATAL_RE.search(lines[i])), None)
    if hit is None:
        print("  MISS: the REX_FATAL line (already demoted?)")
    else:
        print(f"3) REX_FATAL demoted at line {hit + 1} "
              f"(1 line -> {len(FATAL_NEW)})")
        lines[hit:hit + 1] = FATAL_NEW

    end = find_fn_end(lines, fn)
    if end is None:
        print("  FAIL: function end not found after the replacement")
        return 1
    print(f"4) function now spans {fn + 1}..{end + 1}")

    inserts = []
    for pat, msg, where in MARKERS:
        idx = next((i for i in range(fn, end + 1) if re.search(pat, lines[i])), None)
        if idx is None:
            print(f"  MISS marker: {pat}")
            continue
        inserts.append((idx + where, msg))
        print(f"   marker before line {idx + 1 + where} (+{where})")
    inserts.append((end, '  ks("KS 8 SetExecutableModule about to return");'))

    for idx, msg in sorted(inserts, key=lambda t: t[0], reverse=True):
        lines.insert(idx, msg)

    with open(PATH, "w", encoding="utf-8", newline="") as f:
        f.write("\n".join(lines))

    print("5) read back:")
    for i, l in enumerate(lines):
        if 'ks("KS' in l or 'extern "C" void fh1_setup_trace' in l \
                or 'REXSYS_WARN(' in l:
            print(f"   {i + 1:5}: {l.strip()}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
