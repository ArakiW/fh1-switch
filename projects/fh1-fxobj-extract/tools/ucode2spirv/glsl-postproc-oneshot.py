#!/usr/bin/env python3
"""Run glsl-postproc's transform_one on one GLSL file and write the result.

Usage: glsl-postproc-oneshot.py <in.glsl> <out.glsl>
"""
import importlib.util
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
spec = importlib.util.spec_from_file_location('postproc', HERE / 'glsl-postproc.py')
pp = importlib.util.module_from_spec(spec)
spec.loader.exec_module(pp)

if len(sys.argv) != 3:
    print('usage: %s <in.glsl> <out.glsl>' % sys.argv[0], file=sys.stderr)
    sys.exit(2)

src, dst = Path(sys.argv[1]), Path(sys.argv[2])
text = src.read_text(encoding='utf-8', errors='replace')
out = pp.transform_one(text)
dst.parent.mkdir(parents=True, exist_ok=True)
dst.write_text(out, encoding='utf-8')

bindings = [int(m.group(1)) for m in pp.BLOCK_HEADER.finditer(out)]
print('  wrote %s (%d bytes)' % (dst, len(out)))
print('  uniform/buffer bindings: %s unique=%s'
      % (bindings, len(set(bindings)) == len(bindings)))
print('  inPosition declared   : %s' % ('yes' if pp.POS_INPUT_NAME in out else 'no'))
print('  gl_Position reads left : %d' % len(pp.GLPOSITION_READ.findall(out)))
