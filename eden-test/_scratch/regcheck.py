import os, re

REG = r"E:/AI/FH1_SWITCH/.local/pinyon-shift/.local/generated/default/pinyon_shift_register.cpp"
SET = re.compile(r'SetFunction\(\s*(0[xX][0-9A-Fa-f]+)\s*,\s*([A-Za-z0-9_]+)\s*\)')

targets = {"sub_824A2D88", "sub_8249DB50", "sub_824843E8", "sub_823ED888",
           "sub_824839E8", "sub_82E65808", "sub_82E439F0", "sub_82A6D810",
           "sub_8255AE10", "sub_82C00E50"}

found = {}
data = open(REG, "r", encoding="latin-1").read()
for m in SET.finditer(data):
    if m.group(2) in targets:
        found.setdefault(m.group(2), []).append(m.group(1))

for t in sorted(targets):
    print("%-16s -> %s" % (t, found.get(t, "*** NOT REGISTERED ***")))
