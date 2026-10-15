import struct, sys, os, glob

# Minimal SPIR-V walker: find OpEntryPoint and the OpVariable input interface
# for the vertex stage, plus any OpDecorate Location/BuiltIn on them.
WORD = 4

def words(path):
    d = open(path, 'rb').read()
    if len(d) % WORD:
        d = d[:-len(d) % WORD]
    return list(struct.unpack('<%dI' % (len(d) // WORD), d))

# opcode table (only what we need)
OPS = {
    5: 'OpName', 6: 'OpMemberName', 7: 'OpExtInstImport', 11: 'OpExtInst',
    14: 'OpMemoryModel', 15: 'OpEntryPoint', 16: 'OpExecutionMode',
    19: 'OpTypeVoid', 20: 'OpTypeBool', 21: 'OpTypeInt', 22: 'OpTypeFloat',
    23: 'OpTypeVector', 24: 'OpTypeMatrix', 28: 'OpTypeArray',
    30: 'OpTypeStruct', 32: 'OpTypePointer', 33: 'OpTypeFunction',
    43: 'OpConstant', 59: 'OpVariable', 61: 'OpLoad', 62: 'OpStore',
    65: 'OpAccessChain', 71: 'OpDecorate', 72: 'OpMemberDecorate',
    54: 'OpFunction', 56: 'OpFunctionEnd',
    248: 'OpLabel', 253: 'OpReturn', 255: 'OpReturnValue',
    # decorations
    30: 'OpDecorate',
}
DECOR = { 30: 'OpDecorate', 31: 'OpMemberDecorate' }
DECORATION_NAME = {
    0: 'RelaxedPrecision', 1: 'SpecId', 2: 'Block', 3: 'BufferBlock',
    4: 'RowMajor', 5: 'ColMajor', 6: 'ArrayStride', 7: 'MatrixStride',
    11: 'BuiltIn', 30: 'Location', 31: 'Component', 33: 'Offset',
}
STORAGE = { 0: 'UniformConstant', 1: 'Input', 2: 'Uniform', 3: 'Output',
            7: 'Function', 12: 'PushConstant' }

path = sys.argv[1]
w = words(path)
magic = w[0]
print('file      :', os.path.basename(path))
print('magic     : %#x  (%s)' % (magic, 'SPIR-V' if magic == 0x07230203 else 'NOT SPIR-V'))
ver = (w[1] >> 16) & 0xff, (w[1] >> 8) & 0xff
print('version   : %d.%d' % ver)
gen = w[2] & 0xffff
print('generator : %#x' % gen)
print('bound     :', w[3])
print('words     :', len(w))
print()

i = 5
names = {}
types = {}
ptr_storage = {}
var_storage = {}
decor = {}   # id -> list of (decoration, operand)
members = {} # struct id -> [ (off, type) ]
type_names = {}

def parse_string(words, idx):
    # null-terminated ascii starting at word idx
    b = bytearray()
    j = idx
    while j < len(words):
        x = words[j]
        for k in range(4):
            c = (x >> (8 * k)) & 0xff
            if c == 0:
                return b.decode('utf-8', 'replace'), j + 1
            b.append(c)
        j += 1
    return b.decode('utf-8', 'replace'), j

def type_str(tid, depth=0):
    if depth > 6:
        return '...'
    nm = type_names.get(tid)
    if nm:
        return nm
    t = types.get(tid)
    if t is None:
        return '%%%d' % tid
    op = t[0]
    if op == 'OpTypeInt':
        return 'int%s' % ('32u' if (t[2] & 1) else '32')
    if op == 'OpTypeFloat':
        return 'float%d' % t[1]
    if op == 'OpTypeVector':
        return 'vec%d<%s>' % (t[2], type_str(t[1], depth + 1))
    if op == 'OpTypeArray':
        return 'arr[%s;%s]' % (type_str(t[1], depth + 1), t[2])
    if op == 'OpTypeStruct':
        return 'struct{...}'
    if op == 'OpTypePointer':
        return '%s*' % type_str(t[1], depth + 1)
    if op == 'OpTypeMatrix':
        return 'mat<%s;%s>' % (type_str(t[1], depth + 1), t[2])
    return '%s#%d' % (op, tid)

while i < len(w):
    word = w[i]
    op = word & 0xffff
    count = word >> 16
    if count == 0:
        break
    body = w[i + 1:i + count]
    nm = OPS.get(op)
    if op == 5:  # OpName
        s, _ = parse_string(body, 1)
        names[body[0]] = s
    elif op == 30:  # OpDecorate
        if len(body) >= 2:
            decor.setdefault(body[0], []).append((body[1], body[2:]))
    elif op == 31:  # OpMemberDecorate
        if len(body) >= 3:
            members.setdefault(body[0], {}).setdefault(body[1], []).append((body[2], body[3:]))
    elif op in (19,20,21,22,23,24,28,30,32,33,24):
        if body:
            types[body[0]] = (nm, *body[1:])
    elif op == 32:  # OpTypePointer  <id> <storage> <type>
        if len(body) >= 3:
            ptr_storage[body[0]] = (body[1], body[2])
    elif op == 59:  # OpVariable <result-type> <result-id> <storage> [initializer]
        if len(body) >= 3:
            var_storage[body[1]] = (body[0], body[2])
    elif op == 15:  # OpEntryPoint <execution-model> <id> <name...>
        model = body[0]
        mname = {0:'Vertex',1:'TessControl',2:'TessEval',3:'Geometry',4:'Fragment',5:'Compute'}.get(model, str(model))
        if mname == 'Vertex':
            s, _ = parse_string(body, 2)
            print('OpEntryPoint: %s  "%s"' % (mname, s))
    i += count

print()
print('--- Input / Output interface variables ---')
found = False
for vid, (vtype, storage) in sorted(var_storage.items()):
    st = STORAGE.get(storage)
    if st not in ('Input', 'Output'):
        continue
    found = True
    # resolve pointer target type
    tname = type_names.get(vtype, '')
    target = None
    tt = types.get(vtype)
    if tt and tt[0] == 'OpTypePointer':
        target = tt[2]
    d = decor.get(vid, [])
    loc = None; bi = None
    for dec, ops in d:
        dn = DECORATION_NAME.get(dec, str(dec))
        if dec == 30 and ops:
            loc = ops[0]
        if dec == 11 and ops:
            bi = ops[0]
    label = names.get(vid, 'id%d' % vid)
    ty = type_str(target) if target is not None else '?'
    print('  %-7s %-28s type=%-18s loc=%s builtin=%s  %s'
          % (st, label, ty, loc, bi, d if d else ''))
if not found:
    print('  (none)')
print()
print('--- all decorated variables (any stage) ---')
for vid, ds in sorted(decor.items()):
    if vid in var_storage:
        st = STORAGE.get(var_storage[vid][1], '?')
        dn = []
        for dec, ops in ds:
            dn.append(DECORATION_NAME.get(dec, 'dec%d' % dec) + ('=' + ','.join(str(o) for o in ops) if ops else ''))
        print('  %%%-6d %-7s %-30s %s' % (vid, st, names.get(vid, ''), ' '.join(dn)))
