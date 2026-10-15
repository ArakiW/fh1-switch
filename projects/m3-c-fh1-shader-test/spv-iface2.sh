#!/usr/bin/env bash
set -uo pipefail
echo "=== is spirv-dis available? ==="
command -v spirv-dis || echo "  no spirv-dis"
ls /opt/devkitpro/tools/bin/ 2>/dev/null | grep -i spirv || true
echo ""
echo "=== raw dump of the VS interface region (fix the decoration parse) ==="
python3 - <<'PY'
import struct
p = '/work/spv/spirv/Cars/Bentley_paint.00.vs_vs_3_0.ucode.spv'
d = open(p,'rb').read()
w = list(struct.unpack('<%dI' % (len(d)//4), d))

# opcodes we care about
OP_NAME        = 5
OP_DECORATE     = 71
OP_MEMBER_DEC   = 72
OP_ENTRY_POINT  = 15
OP_TYPE_PTR     = 32
OP_VARIABLE     = 59
OP_FUNCTION     = 54
OP_LABEL        = 248
OP_TYPE_VOID    = 19
OP_TYPE_INT     = 21
OP_TYPE_FLOAT   = 22
OP_TYPE_VECTOR  = 23

def rdstr(ws, i):
    b = bytearray(); j = i
    while j < len(ws):
        x = ws[j]
        for k in range(4):
            c = (x >> (8*k)) & 0xff
            if c == 0: return b.decode('utf-8','replace'), j+1
            b.append(c)
        j += 1
    return '', j

names = {}
decor = {}
types = {}
ptr = {}
varst = {}

i = 5
while i < len(w):
    word = w[i]; op = word & 0xffff; cnt = word >> 16
    if cnt == 0: break
    b = w[i+1:i+cnt]
    if op == OP_NAME and len(b) >= 2:
        s, _ = rdstr(b, 1); names[b[0]] = s
    elif op == OP_DECORATE and len(b) >= 2:
        decor.setdefault(b[0], []).append(b[1:])
    elif op == OP_TYPE_PTR and len(b) >= 3:
        ptr[b[0]] = (b[1], b[2])
    elif op == OP_VARIABLE and len(b) >= 3:
        varst[b[1]] = (b[0], b[2])
    elif op in (19,21,22,23,24,28,30,32,33):
        if b: types[b[0]] = (op, *b[1:])
    i += cnt

BUILTIN = {0:'Position',1:'PointSize',3:'ClipDistance',4:'CullDistance',5:'VertexId',6:'InstanceId'}
LOCATION = 30
STORAGE = {0:'UniformConstant',1:'Input',2:'Uniform',3:'Output',7:'Function'}

print('%-7s %-6s %-30s %-22s %s' % ('storage','id','name','type','decorations'))
for vid,(vt,st) in sorted(varst.items()):
    sname = STORAGE.get(st, 'st%d' % st)
    # type is pointer -> target
    tt = types.get(vt)
    tgt = tt[2] if tt and tt[0] == OP_TYPE_PTR and len(tt) >= 3 else None
    tn = '?'
    if tgt in types:
        t = types[tgt]
        if t[0] == OP_TYPE_INT: tn = 'int'
        elif t[0] == OP_TYPE_FLOAT: tn = 'float'
        elif t[0] == OP_TYPE_VECTOR: tn = 'vec%d' % t[2]
        elif t[0] == OP_TYPE_POINTER and len(t) >= 3: tn = 'ptr->%d' % t[2]
        else: tn = 'type%d' % tgt
    ds = []
    for d in decor.get(vid, []):
        if d and d[0] == 11: ds.append('BuiltIn=' + BUILTIN.get(d[1], str(d[1])))
        elif d and d[0] == 30: ds.append('Location=%d' % (d[1] if len(d)>1 else -1))
        elif d and d[0] == 0: ds.append('RelaxedPrecision')
        else: ds.append('dec%d%s' % (d[0], d[1:] if len(d)>1 else ''))
    print('%-7s %-6d %-30s %-22s %s' % (sname, vid, names.get(vid,'')[:30], tn, ' '.join(ds)))
PY
