#!/usr/bin/env python3
"""Bound the XDBF header counts and trace the header, in xdbf_utils.cpp.

Why a script and not the `edit` tool: rexglue sources are git-tracked, and a
whole-file string replace has already broken one of them today (see the
instrument-kernel-state.py header).

Splices by LINE INDEX, not by matching a multi-line block. A block match needs
the exact bytes of a dozen lines inside a shell-quoted Python literal, and
getting one character wrong turns into a silent "anchor not found" that looks
like the source drifted. Line anchors are short, unique, and checkable.

Two changes:

1. Validate header_->entry_count / free_count against the buffer length. They
   are guest memory used unchecked as pointer-advance multipliers. On this
   target an unbacked guest read returns whatever the host heap holds instead
   of faulting, so one garbage count walks a host pointer gigabytes past the
   mapping and the first dereference kills the process with nothing logged.

2. Trace the header fields, so a run says which value was wrong instead of just
   stopping.
"""
import io
import sys

PATH = r"E:\AI\FH1_SWITCH\.local\pinyon-shift\.local\rexglue\src\system\util\xdbf_utils.cpp"

TRACE_BLOCK = """// Boot breadcrumbs, same reason the other instrumented TUs have them: the XDBF
// header is guest memory, and the counts below decide how far this parser walks.
// If they are wrong the parser walks off the end of the mapping and takes the
// process with it, with nothing in the log to say which field was bad.
#ifdef FH1_SETUP_MARKS
extern "C" void fh1_setup_trace(const char*);
#define XDBF_TRACEF(...)                                             \\
  do {                                                               \\
    char fh1_xdbf_buf_[224];                                         \\
    std::snprintf(fh1_xdbf_buf_, sizeof(fh1_xdbf_buf_), __VA_ARGS__); \\
    fh1_setup_trace(fh1_xdbf_buf_);                                  \\
  } while (0)
#else
#define XDBF_TRACEF(...) ((void)0)
#endif
"""

# The four lines the constructor ends on, in order.
TAIL_ANCHORS = [
    "  entries_ = reinterpret_cast<const XbdfEntry*>(ptr);",
    "  files_ = reinterpret_cast<const XbdfFileLoc*>(ptr);",
    "  content_offset_ = ptr;",
]

NEW_TAIL = """  /* Bound the header's counts against the buffer we were actually handed.
   *
   * These fields come out of guest memory and are used, unchecked, as
   * multipliers for pointer advances. A single garbage count turns into a
   * pointer gigabytes past the mapping, and the first dereference of it takes
   * the whole process down with no log line anywhere. Rejecting here turns a
   * hard crash into "no achievements", which is a survivable answer. */
  const size_t entries_end = sizeof(XbdfHeader) + size_t(header_->entry_count) * sizeof(XbdfEntry);
  const size_t files_end = entries_end + size_t(header_->free_count) * sizeof(XbdfFileLoc);
  XDBF_TRACEF("XDBF header @%p size=0x%zx entry_count=%u free_count=%u entry_used=%u",
              data, data_size, static_cast<unsigned>(header_->entry_count),
              static_cast<unsigned>(header_->free_count),
              static_cast<unsigned>(header_->entry_used));
  if (files_end > data_size) {
    XDBF_TRACEF("XDBF reject: directory runs to 0x%zx past the 0x%zx byte buffer", files_end,
                data_size);
    data_ = nullptr;
    header_ = nullptr;
    return;
  }

  entries_ = reinterpret_cast<const XbdfEntry*>(data_ + sizeof(XbdfHeader));

  files_ = reinterpret_cast<const XbdfFileLoc*>(data_ + entries_end);

  content_offset_ = data_ + files_end;
}"""

REJECT_ANCHOR = '  if (header_->magic != kXdbfSignatureXdbf) {'


def find_unique(lines, needle):
    hits = [i for i, l in enumerate(lines) if l == needle]
    if len(hits) != 1:
        raise SystemExit("FAIL: %d matches for %r" % (len(hits), needle))
    return hits[0]


def main():
    with io.open(PATH, "r", encoding="utf-8", newline="") as f:
        text = f.read()
    nl = "\r\n" if "\r\n" in text else "\n"
    lines = text.split(nl)

    if any("XDBF_TRACEF" in l for l in lines):
        print("already instrumented; nothing to do")
        return 0

    # <cstdio> for snprintf, after the last existing include.
    incs = [i for i, l in enumerate(lines) if l.startswith("#include")]
    if not incs:
        raise SystemExit("FAIL: no #include lines found")
    if "#include <cstdio>" not in lines:
        lines.insert(incs[-1] + 1, "#include <cstdio>")

    # Trace macros at namespace scope (a linkage specification is only legal
    # there, not inside a function body).
    ns = find_unique(lines, "namespace rex {")
    lines[ns:ns] = TRACE_BLOCK.split("\n")

    # Reject paths before the walk starts, so a bad magic or a short buffer is
    # visible in the log too.
    rej = find_unique(lines, REJECT_ANCHOR)
    lines[rej + 1:rej + 1] = [
        '    XDBF_TRACEF("XDBF reject: magic=%08X (want XDBF)",',
        "                static_cast<unsigned>(header_->magic));",
    ]
    short = find_unique(lines, "  if (!data || data_size <= sizeof(XbdfHeader)) {")
    lines[short + 1:short + 1] = [
        '    XDBF_TRACEF("XDBF reject: data=%p size=0x%zx (header needs 0x%zx)", data,',
        "                data_size, sizeof(XbdfHeader));",
    ]

    # The tail: from the first anchor through the closing brace after the last.
    first = find_unique(lines, TAIL_ANCHORS[0])
    last = find_unique(lines, TAIL_ANCHORS[2])
    if not (first < last):
        raise SystemExit("FAIL: tail anchors out of order")
    close = last
    while lines[close] != "}":
        close += 1
        if close > last + 5:
            raise SystemExit("FAIL: no closing brace after content_offset_")
    lines[first:close + 1] = NEW_TAIL.split("\n")

    with io.open(PATH, "w", encoding="utf-8", newline="") as f:
        f.write(nl.join(lines))
    print("xdbf_utils.cpp: bounds check + header trace applied")
    return 0


if __name__ == "__main__":
    sys.exit(main())
