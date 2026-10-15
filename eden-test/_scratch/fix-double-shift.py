from pathlib import Path
P = Path(r"E:\AI\FH1_SWITCH\eden-test\_scratch\literal-addrs.py")
t = P.read_text(encoding="utf-8")
old = "        reg[m.group(1)] = u32(int(m.group(2)) << 16)"
new_lines = [
    "        # The stored value is ALREADY shifted.  `lis r11,-32255` leaves",
    "        # -32255*65536 == -2113863680 in the recomp, and that is the literal",
    "        # that appears in ctx.rN.s64.  Shifting a second time is what produced",
    "        # 0x00003B34 last run -- the bare displacement with the lis part gone.",
    "        reg[m.group(1)] = u32(int(m.group(2)))",
]
if old not in t:
    print("FAIL: anchor not found -- inspect before rerunning")
    raise SystemExit(1)
t = t.replace(old, new_lines[0], 1)
# drop the old single line if it survived as part of a multi-line comment we just wrote
P.write_text(t, encoding="utf-8")
print("patched: removed the second shift")