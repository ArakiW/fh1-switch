#!/usr/bin/env bash
set -uo pipefail
echo "=========================================================="
echo " Bentley_paint.00 VS — SPIR-V interface"
echo "=========================================================="
python3 /work/dump-spv-interface.py /work/spv/spirv/Cars/Bentley_paint.00.vs_vs_3_0.ucode.spv

echo ""
echo "=========================================================="
echo " Bentley_paint.01 PS — SPIR-V interface"
echo "=========================================================="
python3 /work/dump-spv-interface.py /work/spv/spirv/Cars/Bentley_paint.01.ps_ps_3_0.ucode.spv

echo ""
echo "=========================================================="
echo " ucode meta (what the Xenos side says about inputs)"
echo "=========================================================="
python3 - <<'PY'
import json, glob, os
for p in sorted(glob.glob('/work/spv/ucode/Cars/Bentley_paint.00.vs_vs_3_0.ucode.meta.json')):
    print(os.path.basename(p))
    d = json.load(open(p))
    def show(o, ind=2):
        if isinstance(o, dict):
            for k, v in o.items():
                if isinstance(v, (dict, list)):
                    print(' '*ind + str(k) + ':')
                    show(v, ind + 2)
                else:
                    print(' '*ind + '%s: %s' % (k, v))
        elif isinstance(o, list):
            for i, v in enumerate(o[:20]):
                if isinstance(v, (dict, list)):
                    print(' '*ind + '[%d]' % i)
                    show(v, ind + 2)
                else:
                    print(' '*ind + '- %s' % v)
    show(d)
PY
