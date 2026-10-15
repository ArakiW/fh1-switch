import re
from pathlib import Path

P = Path(r"E:\AI\FH1_SWITCH\projects\nro-slimming\src\fh1_switch_main_extdata.cpp")
raw = P.read_bytes()
crlf = raw.count(b"\r\n")
t = raw.decode("utf-8")
nl = "\r\n" if crlf else "\n"

# Replace the whole head-print + row-format block.  Line-ending-safe: work on
# LF-normalised text and write back with the endings the file already had.
lines = t.replace("\r\n", "\n").split("\n")
start = next((i for i, l in enumerate(lines)
              if l.strip().startswith("// First 8 bytes in hex")), None)
if start is None:
    print("FAIL: head-print block not found -- re-read before patching")
    raise SystemExit(1)
end = next((i for i in range(start, len(lines))
            if "region=%08X+%08X" in lines[i]), None)
if end is None:
    print("FAIL: end of the row format not found")
    raise SystemExit(1)
# the statement ends one line after the ')' that closes snprintf
close = end
while ");" not in lines[close]:
    close += 1
    if close > end + 6:
        print("FAIL: could not find the closing ');' of the snprintf")
        raise SystemExit(1)

new = [
    "      // First 8 bytes in hex, read AT CALL TIME inside the hook.  The previous",
    "      // version re-read them at flush time, which cannot answer the question that",
    "      // matters: a guest that allocates, fills, uses and releases looks identical",
    "      // to one that dereferenced garbage.  at_call_head is captured while the guest",
    "      // is using the object, so those two cases separate.",
    "      bool all_zero = true;",
    "      for (std::uint32_t j = 0; j < 16; ++j) {",
    "        if (s.at_call_head[j] != 0) { all_zero = false; break; }",
    "      }",
    "      char head[64];",
    "      int k = snprintf(head, sizeof(head), \"%08X:\", s.addr);",
    "      if (k < 0) k = 0;",
    "      for (std::uint32_t j = 0; j < 8; ++j) {",
    "        if (k > 0 && k < (int)sizeof(head) - 4) {",
    "          k += snprintf(head + k, sizeof(head) - k, \" %02X\", s.at_call_head[j]);",
    "        }",
    "      }",
    "      int m = snprintf(line, sizeof(line),",
    "                       \"  STR[%u] %s len=%u x%u site=%08X  %s%s%s%s state=%08X protect=%08X \"",
    "                       \"region=%08X+%08X%s\\n\",",
    "                       i, head, s.len, s.writes, s.site,",
    "                       in_heap ? \"IN-HEAP\" : \"NOT-IN-HEAP\",",
    "                       committed ? \" committed\" : \" UNCOMMITTED\",",
    "                       readable ? \" readable\" : \" NOT-READABLE\",",
    "                       (p ? \"\" : \"  <== TranslateVirtual returned null\"), state, protect,",
    "                       region, region_size,",
    "                       all_zero ? \"  <== ALL ZERO AT CALL TIME: the pointer is garbage,\"",
    "                                     \" not the backing\" : \"\");",
]
lines[start:close + 1] = new
out = "\n".join(lines)
if crlf:
    out = out.replace("\n", "\r\n")
P.write_bytes(out.encode("utf-8"))

after = P.read_bytes()
print("patched lines %d..%d" % (start + 1, close + 1))
print("line endings preserved: CRLF %d -> %d" % (crlf, after.count(b"\r\n")))
txt = after.decode("utf-8")
for probe in ("at_call_head[j]", "ALL ZERO AT CALL TIME", "bool all_zero"):
    print("  %-28s present=%s" % (probe, probe in txt))