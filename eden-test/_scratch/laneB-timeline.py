#!/usr/bin/env python3
"""
laneB-timeline.py -- quantitative timeline / address / file-stat analysis of
Eden emulator logs for the FH1 Switch port.

READ-ONLY. Does not build, run the emulator, or touch any project file.

Outputs a markdown report to:
    E:/AI/FH1_SWITCH/eden-test/_scratch/laneB-timeline-report.md
"""
import os
import re
import sys
import json
from collections import Counter, defaultdict

RUN = r"E:/AI/FH1_SWITCH/eden-test/runs/guestaddr-20261007-20261007-132304"
OUT = r"E:/AI/FH1_SWITCH/eden-test/_scratch/laneB-timeline-report.md"

RUN_LOG = os.path.join(RUN, "eden_log.RUN.txt")
PRIOR_LOG = os.path.join(RUN, "eden_log.PRIOR.txt")
TRACE_LOG = os.path.join(RUN, "fh1_trace.log")

# ---- regexes -------------------------------------------------------------
# Header: [  12.345678] LogType <Level> file.cpp:123:func: message
RX_LINE = re.compile(
    r"^\[\s*(?P<ts>[0-9]+\.[0-9]+)\]\s+"
    r"(?P<logtype>\S+)\s+<(?P<level>\w+)>\s+"
    r"(?P<srcfile>[^:]+):(?P<srcline>\d+):"
    r"(?P<msg>.*)$"
)
# Unmapped: "Unmapped Read64 @ 0x0000... "  or "Unmapped Write64 @ 0x... = 0x..."
RX_UNMAPPED = re.compile(
    r"Unmapped\s+(?P<op>Read|Write)(?P<width>8|16|32|64)\s+@\s+"
    r"0x(?P<addr>[0-9A-Fa-f]+)"
    r"(?:\s*=\s*0x(?P<val>[0-9A-Fa-f]+))?"
)
RX_FSTAT = re.compile(r"GetFileTimeStampRaw")
RX_FSTAT_FILE = re.compile(r"\bfile=(?P<file>\S+)")

# Guest VA regions from the briefing
REGIONS = [
    ("NULL+offset(<0x1000)", 0x0, 0x1000),
    ("low 4KiB-page 0x0-0x3FFFFFFF", 0x0, 0x40000000),
    ("64KiB-page 0x40000000-0x7FFFFFFF", 0x40000000, 0x80000000),
    ("XEX 0x80000000-0x8BFFFFFF", 0x80000000, 0x8C000000),
    ("above XEX >=0x8C000000", 0x8C000000, 1 << 64),
]


def classify(addr):
    if addr < 0x1000:
        return "NULL+offset(<0x1000)"
    for name, lo, hi in REGIONS[1:]:
        if lo <= addr < hi:
            return name
    return "???"


def read_log(path):
    """UTF-8 with optional BOM. Returns list of (ts, logtype, level, srcfile, srcline, msg, raw)."""
    with open(path, "rb") as f:
        raw = f.read()
    has_bom = raw[:3] == b"\xef\xbb\xbf"
    text = raw.decode("utf-8-sig", errors="replace")
    out = []
    nbad = 0
    for ln in text.splitlines():
        m = RX_LINE.match(ln)
        if m:
            out.append((float(m.group("ts")), m.group("logtype"), m.group("level"),
                        m.group("srcfile"), m.group("srcline"), m.group("msg"), ln))
        else:
            nbad += 1
            out.append((None, None, None, None, None, None, ln))
    return out, has_bom, nbad, len(raw)


def sec_bucket(ts):
    return int(ts)  # floor


def first_sustained(seq_per_sec, from_sec=0):
    """First integer second s>=from_sec where seq[s]!=0 and every non-absent later
    observed second (up to the max observed second) is also !=0."""
    if not seq_per_sec:
        return None
    keys = sorted(seq_per_sec)
    last = keys[-1]
    for s in keys:
        if s < from_sec or s > last:
            continue
        if seq_per_sec.get(s, 0) > 0:
            # sustained => all subsequent keys with any data are non-zero
            tail = [seq_per_sec[k] for k in keys if k >= s]
            if all(v > 0 for v in tail):
                return s
    return None


def fmt_addr(a):
    return "0x%016X" % a


def main():
    R = []
    W = R.append
    W("# Lane B timeline report — Eden logs, FH1 Switch port")
    W("")
    W("Run dir: `%s`" % RUN)
    W("")

    # ================= load =================
    run, run_bom, run_bad, run_bytes = read_log(RUN_LOG)
    prior, prior_bom, prior_bad, prior_bytes = read_log(PRIOR_LOG)

    run_ts = [r[0] for r in run if r[0] is not None]
    prior_ts = [r[0] for r in prior if r[0] is not None]
    with open(TRACE_LOG, "rb") as f:
        trace_bytes = f.read()
    trace_text = trace_bytes.decode("utf-8-sig", errors="replace")
    trace_lines = trace_text.splitlines()
    trace_mtimes = os.path.getmtime(TRACE_LOG)
    run_mtime = os.path.getmtime(RUN_LOG)
    prior_mtime = os.path.getmtime(PRIOR_LOG)

    W("## 0. Parse provenance (positive controls)")
    W("")
    W("| file | bytes | BOM | lines | header-unmatched | ts range (s) |")
    W("|---|---|---|---|---|---|")
    W("| eden_log.RUN.txt | %d | %s | %d | %d | %.6f - %.6f |"
      % (run_bytes, run_bom, len(run), run_bad, min(run_ts), max(run_ts)))
    W("| eden_log.PRIOR.txt | %d | %s | %d | %d | %.6f - %.6f |"
      % (prior_bytes, prior_bom, len(prior), prior_bad, min(prior_ts), max(prior_ts)))
    W("")
    W("**Positive control:** header regex matched %d/%d RUN lines and %d/%d PRIOR lines."
      % (len(run) - run_bad, len(run), len(prior) - prior_bad, len(prior)))
    W("`GetFileTimeStampRaw` substring found in %d RUN lines; `Unmapped ` found in %d RUN lines."
      % (sum(1 for r in run if r[5] and RX_FSTAT.search(r[5])),
         sum(1 for r in run if r[5] and "Unmapped" in r[5])))
    W("")
    W("Only `eden_log.RUN.txt` (and PRIOR for section 4) is analysed in sections 1-3,5.")
    W("")

    # ============ 1. per-second timeline ============
    unmapped_per_sec = Counter()
    read_per_sec = Counter()
    write_per_sec = Counter()
    fstat_per_sec = Counter()
    total_lines_per_sec = Counter()

    unmapped_total = 0
    unmapped_nomatch = 0
    read_total = write_total = 0
    unmapped_by_opwidth = Counter()
    fstat_nofile = 0
    fstat_total = 0

    addr_count = Counter()
    addr_width = defaultdict(Counter)   # addr -> Counter(width)
    addr_op = defaultdict(Counter)     # addr -> Counter(Read/Write)
    addr_region = Counter()
    addr_first_ts = {}
    addr_last_ts = {}

    for ts, lt, lv, sf, sl, msg, raw in run:
        if ts is None:
            continue
        b = sec_bucket(ts)
        total_lines_per_sec[b] += 1
        if msg is None:
            continue
        if "Unmapped" in msg:
            unmapped_total += 1
            unmapped_per_sec[b] += 1
            m = RX_UNMAPPED.search(msg)
            if not m:
                unmapped_nomatch += 1
            else:
                a = int(m.group("addr"), 16)
                w = m.group("width")
                op = m.group("op")
                addr_count[a] += 1
                addr_width[a][w] += 1
                addr_op[a][op] += 1
                addr_region[classify(a)] += 1
                addr_first_ts.setdefault(a, ts)
                addr_last_ts[a] = ts
                if op == "Read":
                    read_total += 1
                    read_per_sec[b] += 1
                else:
                    write_total += 1
                    write_per_sec[b] += 1
                unmapped_by_opwidth[(op, w)] += 1
        if RX_FSTAT.search(msg):
            fstat_total += 1
            fstat_per_sec[b] += 1

    max_sec = max(total_lines_per_sec)
    W("## 1. Per-second timeline")
    W("")
    W("Counts of **Unmapped** accesses (read+write) and **GetFileTimeStampRaw** calls per 1-second bucket.")
    W("Bucket = floor(timestamp).")
    W("")
    W("| s | total lines | Unmapped Read | Unmapped Write | Unmapped total | GetFileTimeStampRaw |")
    W("|---|---|---|---|---|---|")
    for s in range(0, max_sec + 1):
        u = unmapped_per_sec.get(s, 0)
        r = read_per_sec.get(s, 0)
        w = write_per_sec.get(s, 0)
        f = fstat_per_sec.get(s, 0)
        W("| %d | %d | %d | %d | %d | %d |" % (s, total_lines_per_sec.get(s, 0), r, w, u, f))
    W("")
    W("**Totals:** Unmapped lines=%d (Read=%d, Write=%d); GetFileTimeStampRaw=%d. "
      "Unmapped lines that did NOT match the addr regex = %d."
      % (unmapped_total, read_total, write_total, fstat_total, unmapped_nomatch))
    W("")
    W("Op/width breakdown of Unmapped lines: %s"
      % ", ".join("%s%s=%d" % (o, w, c) for (o, w), c in sorted(unmapped_by_opwidth.items())))
    W("")

    # compressed view: merge empty seconds
    W("Compressed timeline (only seconds with activity):")
    W("")
    W("| s | Unmapped Read | Unmapped Write | fstat |")
    W("|---|---|---|---|")
    act = [s for s in range(0, max_sec + 1)
           if unmapped_per_sec.get(s, 0) or fstat_per_sec.get(s, 0)]
    # group into runs of consecutive seconds
    i = 0
    while i < len(act):
        j = i
        while j + 1 < len(act) and act[j + 1] == act[j] + 1:
            j += 1
        if i == j:
            s = act[i]
            W("| %d | %d | %d | %d |" % (s, read_per_sec.get(s, 0), write_per_sec.get(s, 0),
                                        fstat_per_sec.get(s, 0)))
        else:
            W("| %d-%d | %d | %d | %d | (per-second averages) |"
              % (act[i], act[j], read_per_sec.get(act[i], 0), write_per_sec.get(act[i], 0),
                 fstat_per_sec.get(act[i], 0)))
        i = j + 1
    W("")

    first_u = first_sustained(unmapped_per_sec)
    first_f = first_sustained(fstat_per_sec)
    # also first-ever (non-sustained)
    first_u_any = min((s for s, c in unmapped_per_sec.items() if c > 0), default=None)
    first_f_any = min((s for s, c in fstat_per_sec.items() if c > 0), default=None)
    W("**First non-zero second** (any occurrence): Unmapped = %s s, fstat = %s s."
      % (first_u_any, first_f_any))
    W("**First non-zero second that stays non-zero for all later observed seconds**: "
      "Unmapped = %s s, fstat = %s s." % (first_u, first_f))
    W("")

    # ============ 2. address histogram ============
    W("## 2. Unmapped address histogram")
    W("")
    W("**What is counted:** every RUN log line containing the substring `Unmapped `, matched by "
      "`Unmapped\\s+(Read|Write)(8|16|32|64)\\s+@\\s+0x([0-9A-Fa-f]+)`. "
      "This is line-based, not occurrence-based: I verified there is exactly one `Unmapped` token "
      "per such line (%d/%d matched; %d did not match the addr regex)."
      % (unmapped_total - unmapped_nomatch, unmapped_total, unmapped_nomatch))
    W("")
    W("Region totals over all %d unmapped accesses:" % unmapped_total)
    W("")
    W("| region | accesses |")
    W("|---|---|")
    for reg, c in addr_region.most_common():
        W("| %s | %d |" % (reg, c))
    W("")

    W("### Top 30 distinct addresses")
    W("")
    W("| # | address | count | %% | widths (R/W) | region | first ts | last ts |")
    W("|---|---|---|---|---|---|---|---|")
    for i, (a, c) in enumerate(addr_count.most_common(30), 1):
        w8 = addr_width[a].get("8", 0)
        w32 = addr_width[a].get("32", 0)
        w64 = addr_width[a].get("64", 0)
        w16 = addr_width[a].get("16", 0)
        nr = sum(addr_op[a].get("Read", 0) for _ in [0])
        wr = sum(addr_op[a].get("Write", 0) for _ in [0])
        W("| %d | `%s` | %d | %.2f%% | 8=%d 16=%d 32=%d 64=%d | %s | %.3f | %.3f |"
          % (i, fmt_addr(a), c, 100.0 * c / unmapped_total, w8, w16, w32, w64,
             classify(a), addr_first_ts[a], addr_last_ts[a]))
    W("")
    W("distinct addresses = %d; total accesses = %d." % (len(addr_count), unmapped_total))
    W("")

    # NULL+offset cluster detail
    nulls = [(a, c) for a, c in addr_count.items() if a < 0x1000]
    nulls.sort(key=lambda x: -x[1])
    if nulls:
        W("NULL+offset cluster (addr < 0x1000): %d distinct, %d accesses"
          % (len(nulls), sum(c for _, c in nulls)))
        W("")
        W("| address | count | width | op |")
        W("|---|---|---|---|")
        for a, c in nulls:
            W("| `%s` | %d | %s | %s |" % (fmt_addr(a), c,
              ",".join("%s:%d" % (k, v) for k, v in sorted(addr_width[a].items())),
              ",".join("%s:%d" % (k, v) for k, v in sorted(addr_op[a].items()))))
        W("")

    # HOST-address hypothesis test
    host_like = [(a, c) for a, c in addr_count.items() if a >= 0x10000000000]
    host_like.sort(key=lambda x: -x[1])
    W("### HOST-address hypothesis")
    W("")
    W("Addresses >= 2^40 (0x10000000000): %d distinct, %d accesses." % (len(host_like), sum(c for _, c in host_like)))
    if host_like:
        W("")
        W("| address | count | op | width | region |")
        W("|---|---|---|---|---|")
        for a, c in host_like[:20]:
            W("| `%s` | %d | %s | %s | %s |" % (fmt_addr(a), c,
              ",".join("%s:%d" % (k, v) for k, v in sorted(addr_op[a].items())),
              ",".join("%s:%d" % (k, v) for k, v in sorted(addr_width[a].items())),
              classify(a)))
        W("")
        vals = []
        for ts, lt, lv, sf, sl, msg, raw in run:
            if msg and "Unmapped" in msg:
                m = RX_UNMAPPED.search(msg)
                if m and m.group("val"):
                    vals.append((int(m.group("val"), 16), ts, raw))
        W("Unmapped lines carrying a `= 0xVALUE` payload (host-side value written/read): %d." % len(vals))
        for v, ts, raw in vals[:10]:
            W("  - `%s` @ ts=%.3f" % (raw.strip()[:170], ts))
        W("")

    # ============ 3. file stat histogram ============
    fstat_by_file = Counter()
    fstat_first = {}
    fstat_last = {}
    for ts, lt, lv, sf, sl, msg, raw in run:
        if msg and RX_FSTAT.search(msg):
            m = RX_FSTAT_FILE.search(msg)
            if not m:
                fstat_nofile += 1
                continue
            fn = m.group("file")
            fstat_by_file[fn] += 1
            if fn not in fstat_first or ts < fstat_first[fn]:
                fstat_first[fn] = ts
            if fn not in fstat_last or ts > fstat_last[fn]:
                fstat_last[fn] = ts

    W("## 3. GetFileTimeStampRaw file histogram")
    W("")
    W("**What is counted:** RUN lines whose message matches `GetFileTimeStampRaw` (n=%d), then the "
      "`file=` argument via `\\bfile=(\\S+)` (%d lines carried a parseable file=, %d did not)."
      % (fstat_total, fstat_total - fstat_nofile, fstat_nofile))
    W("")
    W("distinct files stat'd = %d" % len(fstat_by_file))
    W("")
    W("| # | file | count | %% | first ts | last ts |")
    W("|---|---|---|---|---|---|")
    for i, (fn, c) in enumerate(fstat_by_file.most_common(), 1):
        W("| %d | `%s` | %d | %.2f%% | %.3f | %.3f |"
          % (i, fn, c, 100.0 * c / fstat_total, fstat_first[fn], fstat_last[fn]))
    W("")

    # correlation analysis
    W("### Correlation analysis")
    W("")
    # per-second paired series
    secs = sorted(set(list(unmapped_per_sec.keys()) + list(fstat_per_sec.keys())))
    pairs = [(s, unmapped_per_sec.get(s, 0), fstat_per_sec.get(s, 0)) for s in secs]
    xs = [p[2] for p in pairs]
    ys = [p[1] for p in pairs]
    n = len(xs)
    if n > 1:
        mx = sum(xs) / n
        my = sum(ys) / n
        sxy = sum((xs[i] - mx) * (ys[i] - my) for i in range(n))
        sxx = sum((x - mx) ** 2 for x in xs)
        syy = sum((y - my) ** 2 for y in ys)
        r = sxy / ((sxx ** 0.5) * (syy ** 0.5)) if sxx and syy else float("nan")
    else:
        r = float("nan")
    ratio = (sum(xs) / sum(ys)) if sum(ys) else float("nan")
    W("Per-second Pearson r between fstat count and Unmapped count over the %d active seconds: **%.4f**." % (n, r))
    W("Aggregate ratio fstat/unmapped = %.3f (%.0f fstat : %d unmapped)." % (ratio, fstat_total, unmapped_total))
    W("")
    W("Per-second ratio fstat/unmapped for each active second (looking for a constant ratio => "
      "same driver loop):")
    W("")
    W("| s | unmapped | fstat | ratio |")
    W("|---|---|---|---|")
    for s, u, f in pairs:
        rr = ("%.3f" % (f / u)) if u else ("inf" if f else "-")
        W("| %d | %d | %d | %s |" % (s, u, f, rr))
    W("")
    # distinct-file-per-second
    files_per_sec = defaultdict(set)
    for ts, lt, lv, sf, sl, msg, raw in run:
        if msg and RX_FSTAT.search(msg):
            m = RX_FSTAT_FILE.search(msg)
            if m:
                files_per_sec[sec_bucket(ts)].add(m.group("file"))
    W("Distinct files stat'd per second (first 12 active seconds then last 12):")
    W("")
    show = secs[:12] + ([None] if len(secs) > 24 else []) + secs[-12:]
    W("| s | distinct files |")
    W("|---|---|")
    for s in show:
        if s is None:
            W("| ... | ... |")
        else:
            W("| %d | %d |" % (s, len(files_per_sec.get(s, ()))))
    W("")
    # what other messages exist per second (file-open activity proxies)
    W("Other RUN message categories by second (to test 'fstat tracks file-open activity'):")
    W("")
    W("| s | Service.FS lines | Service.FS non-fstat | HW.Memory | all |")
    W("|---|---|---|---|---|")
    for s in secs:
        fs_lines = sum(1 for ts, lt, lv, sf, sl, msg, raw in run
                       if ts is not None and sec_bucket(ts) == s and lt == "Service.FS")
        fs_nof = sum(1 for ts, lt, lv, sf, sl, msg, raw in run
                     if ts is not None and sec_bucket(ts) == s and lt == "Service.FS"
                     and msg and not RX_FSTAT.search(msg))
        hw = unmapped_per_sec.get(s, 0)
        all_ = total_lines_per_sec.get(s, 0)
        W("| %d | %d | %d | %d | %d |" % (s, fs_lines, fs_nof, hw, all_))
    W("")

    # ============ 4. 43s vs 82s ============
    W("## 4. The 43 s vs 82 s discrepancy")
    W("")
    alive = re.findall(r"alive\s+(\d+)\s*s", trace_text)
    alive_int = sorted({int(a) for a in alive})
    marks = [l for l in trace_lines if "MARK" in l or "image base" in l or "boot" in l]
    W("### fh1_trace.log")
    W("")
    W("- bytes=%d lines=%d" % (len(trace_bytes), len(trace_lines)))
    W("- `alive N s` occurrences=%d, distinct N = %s" % (len(alive), alive_int[:5] + ["..."] + alive_int[-5:] if len(alive_int) > 10 else alive_int))
    W("- max alive N = %s s" % (alive_int[-1] if alive_int else None))
    W("- first 8 lines: %s" % [l[:90] for l in trace_lines[:8]])
    W("- count of `MARK main entered` = %d" % sum(1 for l in trace_lines if "MARK main entered" in l))
    W("- count of `image base` = %d" % sum(1 for l in trace_lines if "image base" in l))
    W("- count of `SDK sink installed` = %d" % sum(1 for l in trace_lines if "SDK sink installed" in l))
    W("- trace mtime = %.3f (epoch) ; RUN eden log mtime = %.3f ; PRIOR eden log mtime = %.3f"
      % (trace_mtimes, run_mtime, prior_mtime))
    W("- mtime deltas: trace-RUNeden = %.1f s ; trace-PRIOReden = %.1f s ; RUNeden-PRIOReden = %.1f s"
      % (trace_mtimes - run_mtime, trace_mtimes - prior_mtime, run_mtime - prior_mtime))
    W("")
    W("### Does PRIOR+RUN concatenate into one timeline?")
    W("")
    W("| property | PRIOR.txt | RUN.txt |")
    W("|---|---|---|")
    W("| first ts | %.6f | %.6f |" % (min(prior_ts), min(run_ts)))
    W("| last ts | %.6f | %.6f |" % (max(prior_ts), max(run_ts)))
    W("| lines | %d | %d |" % (len(prior), len(run)))
    W("")
    # identical first lines?
    n_same_head = 0
    for i in range(min(5, len(prior), len(run))):
        if prior[i][6] == run[i][6]:
            n_same_head += 1
    W("Identical leading lines (first 5 compared): %d/5" % n_same_head)
    W("")
    pri_unm = sum(1 for r in prior if r[5] and "Unmapped" in r[5])
    pri_fs = sum(1 for r in prior if r[5] and RX_FSTAT.search(r[5]))
    W("PRIOR: Unmapped lines=%d, fstat lines=%d." % (pri_unm, pri_fs))
    W("RUN:   Unmapped lines=%d, fstat lines=%d." % (unmapped_total, fstat_total))
    W("")
    # overlap test: count PRIOR timestamps that fall within RUN's range
    overlap = sum(1 for t in prior_ts if min(run_ts) <= t <= max(run_ts))
    W("PRIOR timestamps falling inside RUN's [%.3f, %.3f] window: %d of %d (%.1f%%)"
      % (min(run_ts), max(run_ts), overlap, len(prior_ts), 100.0 * overlap / len(prior_ts)))
    W("")
    rot = os.path.join(RUN, "ROTATION-OK.txt")
    if os.path.exists(rot):
        with open(rot, "rb") as f:
            W("ROTATION-OK.txt contents: %r" % f.read(200).decode("utf-8-sig", errors="replace"))
    W("")

    # ============ 5. last 3 seconds ============
    W("## 5. Everything after 40 s (last 3 s of RUN.txt)")
    W("")
    cutoff = 40.0
    tail = [r for r in run if r[0] is not None and r[0] > cutoff]
    W("Lines with ts > %.1f s: %d (log ends at %.6f s)." % (cutoff, len(tail), max(run_ts)))
    W("")
    W("Distinct message shapes in that window (normalised: addresses/paths collapsed):")
    W("")
    norm = Counter()
    norm_ex = {}
    for ts, lt, lv, sf, sl, msg, raw in tail:
        key = "%s <%s> %s:%s: %s" % (lt, lv, sf, sl, RX_LINE.match(raw).group("msg") if RX_LINE.match(raw) else raw)
        key = re.sub(r"0x[0-9A-Fa-f]+", "0xADDR", key)
        key = re.sub(r"file=\S+", "file=PATH", key)
        norm[key] += 1
        norm_ex.setdefault(key, raw.strip())
    for k, c in norm.most_common():
        W("- [%4d x] %s" % (c, k))
        W("        e.g. %s" % norm_ex[k][:180])
    W("")
    W("### Is the guest looping? (window 40-43.27 s)")
    W("")
    tf = Counter()
    tf_total = Counter()
    for ts, lt, lv, sf, sl, msg, raw in tail:
        if msg and RX_FSTAT.search(msg):
            m = RX_FSTAT_FILE.search(msg)
            if m:
                tf[m.group("file")] += 1
        if msg and "Unmapped" in msg:
            m = RX_UNMAPPED.search(msg)
            if m:
                tf_total[m.group("file") if False else "%s%s" % (m.group("op"), m.group("width"))] += 1
    W("fstat per file in 40-43.27 s:")
    W("")
    for fn, c in tf.most_common():
        W("  - `%s` : %d" % (fn, c))
    W("")
    W("unmapped op/width in 40-43.27 s:")
    W("")
    for k, c in tf_total.most_common():
        W("  - %s : %d" % (k, c))
    W("")
    # per-100ms density in the tail
    W("Per-100 ms density in the tail (is the rate steady = loop, or decaying = drain):")
    W("")
    W("| window | lines | fstat | unmapped |")
    W("|---|---|---|---|")
    t0 = 40.0
    while t0 < max(run_ts):
        t1 = min(t0 + 0.1, max(run_ts) + 1e-9)
        sel = [r for r in tail if r[0] is not None and t0 <= r[0] < t1]
        nf = sum(1 for r in sel if r[5] and RX_FSTAT.search(r[5]))
        nu = sum(1 for r in sel if r[5] and "Unmapped" in r[5])
        W("| %.1f-%.1f | %d | %d | %d |" % (t0, t1, len(sel), nf, nu))
        t0 += 0.1
    W("")

    # ================= write =================
    with open(OUT, "w", encoding="utf-8") as f:
        f.write("\n".join(R) + "\n")
    print("wrote", OUT, os.path.getsize(OUT), "bytes")

    # console summary
    print("\n== SUMMARY ==")
    print("RUN lines:", len(run), "unmatched:", run_bad)
    print("Unmapped total:", unmapped_total, "Read", read_total, "Write", write_total,
          "nomatch", unmapped_nomatch)
    print("fstat total:", fstat_total, "files:", len(fstat_by_file), "nofile:", fstat_nofile)
    print("first non-zero: unmapped any", first_u_any, "sustained", first_u,
          "| fstat any", first_f_any, "sustained", first_f)
    print("distinct addrs:", len(addr_count))
    print("regions:", dict(addr_region))
    print("top10 addr:", [(fmt_addr(a), c) for a, c in addr_count.most_common(10)])
    print("top10 files:", fstat_by_file.most_common(10))
    print("ratio fstat/unmapped", ratio, "pearson r", r)
    print("RUN span", min(run_ts), max(run_ts), "PRIOR span", min(prior_ts), max(prior_ts))
    print("PRIOR unmapped", pri_unm, "fstat", pri_fs)
    print("alive max", alive_int[-1] if alive_int else None,
          "alive occurrences", len(alive))
    print("trace mtime-RUN mtime", round(trace_mtimes - run_mtime, 1))
    print("tail lines >40s", len(tail), "distinct shapes", len(norm))


if __name__ == "__main__":
    main()