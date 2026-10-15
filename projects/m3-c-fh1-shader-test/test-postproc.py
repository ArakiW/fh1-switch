#!/usr/bin/env python3
"""Verify the two new glsl-postproc rules on the real FH1 vertex shader.

Rule 7  — declare the missing position input, redirect gl_Position reads.
Rule 8  — give every uniform/buffer block a distinct binding number.

Input : the ORIGINAL SPIRV-Cross output, before any post-processing.
Output: the same file after transform_one(), showing the before/after diff of
        the declaration block and the main() body.
"""
import re
import sys
import importlib.util
from pathlib import Path

src = Path('/work/spv/glsl/Cars/Bentley_paint.00.vs_vs_3_0.ucode.vert.glsl')
text = src.read_text(encoding='utf-8', errors='replace')

PP_PATH = Path('/work/pp/glsl-postproc.py')
if not PP_PATH.exists():
    PP_PATH = Path(__file__).parent / 'glsl-postproc.py'
spec = importlib.util.spec_from_file_location('postproc', PP_PATH)
pp = importlib.util.module_from_spec(spec)
spec.loader.exec_module(pp)

print('=== BEFORE: block headers ===')
for m in pp.BLOCK_HEADER.finditer(text):
    print('   %s' % m.group(0).replace('\n', ' ')[:96])
print('   gl_Position reads : %d' % len(pp.GLPOSITION_READ.findall(text)))
print('   gl_Position writes: %d' % sum(1 for l in text.split('\n')
                                        if pp.GLPOSITION_WRITE.search(l)))
print('   inPosition decl  : %s' % ('yes' if pp.POS_INPUT_NAME in text else 'NO'))

out = pp.transform_one(text)

print()
print('=== AFTER: block headers ===')
for m in pp.BLOCK_HEADER.finditer(out):
    print('   %s' % m.group(0).replace('\n', ' ')[:96])
bindings = [int(m.group(1)) for m in pp.BLOCK_HEADER.finditer(out)]
print('   bindings: %s  unique=%s' % (bindings, len(set(bindings)) == len(bindings)))
print('   gl_Position reads : %d' % len(pp.GLPOSITION_READ.findall(out)))
print('   gl_Position writes: %d' % sum(1 for l in out.split('\n')
                                        if pp.GLPOSITION_WRITE.search(l)))
print('   inPosition decl  : %s' % ('yes' if pp.POS_INPUT_NAME in out else 'NO'))

print()
print('=== AFTER: declaration block ===')
for ln in out.split('\n')[:12]:
    print('   ' + ln)

print()
print('=== AFTER: the transform (the part that matters) ===')
body = out.split('void main()')[-1]
for ln in body.split('\n'):
    s = ln.strip()
    if 'inPosition' in s or 'gl_Position' in s or 'ndc_scale' in s or 'ndc_offset' in s:
        print('   ' + s)

Path('/work/build/pipeline/Bentley_vs_postproc.glsl').parent.mkdir(parents=True, exist_ok=True)
Path('/work/build/pipeline/Bentley_vs_postproc.glsl').write_text(out, encoding='utf-8')
print()
print('written: /work/build/pipeline/Bentley_vs_postproc.glsl (%d bytes)' % len(out))
