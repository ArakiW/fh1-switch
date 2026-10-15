#!/usr/bin/env python3
"""Remove exactly the three weak POSIX override function DEFINITIONS
(keeping everything else, including log_stack_info/setup_heap which sit
between them). Brace-matched so nested bodies go too."""
import re, sys

path = sys.argv[1]
src = open(path).read()
targets = [
    ('ssize_t pread(', 'pread'),
    ('ssize_t pwrite(', 'pwrite'),
    ('int openat(', 'openat'),
]
removed = []
for decl, name in targets:
    # find the definition (has a body) not the prototype
    m = re.search(re.escape(decl), src)
    if not m:
        continue
    start = m.start()
    # walk forward to the opening brace of the body
    i = src.find('{', start)
    if i == -1:
        continue
    depth = 0
    j = i
    while j < len(src):
        if src[j] == '{':
            depth += 1
        elif src[j] == '}':
            depth -= 1
            if depth == 0:
                break
        j += 1
    # swallow trailing newline
    end = j + 1
    while end < len(src) and src[end] == '\n':
        end += 1
    removed.append(name)
    src = src[:start] + '/* %s override removed (broke libnx file access on hardware) */\n' % name + src[end:]

open(path, 'w').write(src)
print('  removed definitions: %s (file now %d bytes)' % (', '.join(removed), len(src)))
