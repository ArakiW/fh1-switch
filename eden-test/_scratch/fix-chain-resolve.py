from pathlib import Path
P = Path(r"E:\AI\FH1_SWITCH\eden-test\_scratch\chain-resolve.py")
t = P.read_text(encoding="utf-8")

# 1) anchor on the FIRST CHAIN line of the last report, not the last CHAIN line
#    in the file (which is the hop-4 line, so only one level got parsed).
t = t.replace(
    'starts = [i for i, l in enumerate(lines) if "CHAIN " in l]',
    'starts = [i for i, l in enumerate(lines) if l.strip().startswith("CHAIN sub_82C06AD8")]\n'
    'if not starts:\n'
    '    print("no CHAIN block"); raise SystemExit(1)')

# 2) the old-format branch hardcoded total_calls=0, which then printed
#    "HOOK NEVER REACHED" for a level that plainly had SITE lines under it.
#    Compute the total from the sites instead.
t = t.replace(
    '            level = [m.group(1), 0, int(m.group(2)), "", 0, "", []]\n'
    '            continue',
    '            level = [m.group(1), -1, int(m.group(2)), "", -1, "", []]\n'
    '            continue')
t = t.replace(
    'if not sites:\n        print("      no SITE lines parsed")\n        continue',
    'if not sites:\n        print("      no SITE lines parsed")\n        continue\n'
    '    if total < 0:\n'
    '        total = shown_calls = sum(c for _, c in sites)\n'
    '    if capnote == "" and shown < total:\n'
    '        capnote = "OLD FORMAT: total derived from the SITE lines"')

P.write_text(t, encoding="utf-8")
print("patched: report anchoring + old-format totals")