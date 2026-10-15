import re
import sys

path = sys.argv[1]
text = open(path).read()
print('input first 200:', repr(text[:200]))
new = re.sub(r'(#version\s+\d+\s+es\s*\n)', r'\1#define gl_VertexIndex gl_VertexID\n', text, count=1)
print('changed:', new != text)
print('output first 200:', repr(new[:200]))