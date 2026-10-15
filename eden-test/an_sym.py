import re, struct, collections
STAGE = r"E:\AI\FH1_SWITCH\projects\nro-slimming\stage"
BLOB  = STAGE + r"\ppc_func_mappings.bin"
BIG   = r"E:\AI\FH1_SWITCH\gen\ppc_func_mappings.bin"
TABLE = STAGE + r"\kHostTable.cpp"
K=0x31314846

def load_names(path):
    rx=re.compile(r"^\s+(\w+),\s*//\s*\[\d+\]\s*$")
    return [m.group(1) for m in (rx.match(l) for l in open(path,encoding="utf-8",errors="replace")) if m]
def load(path):
    raw=open(path,"rb").read()
    magic,ver,count,_=struct.unpack_from("<IIII",raw,0)
    assert magic==K, hex(magic)
    ents=[struct.unpack_from("<II",raw,16+i*8) for i in range(count)]
    return ver,count,ents
def resolve(ents,names,addr):
    for i,(g,o) in enumerate(ents):
        if g==addr: return ("EXACT",i,g,o,names[o] if o<len(names) else "?")
    best=None
    for i,(g,o) in enumerate(ents):
        if g<=addr and (best is None or g>best[1]): best=(i,g,o)
    i,g,o=best
    nxt=ents[i+1][0] if i+1<len(ents) else None
    return ("CONTAINING",i,g,o,names[o] if o<len(names) else "?",nxt)

names=load_names(TABLE)
ver,count,ents=load(BLOB)
ords=[o for _,o in ents]
print("stage blob: ver=%d entries=%d names=%d  ordinal range %d..%d  distinct ordinals=%d"%(
    ver,count,len(names),min(ords),max(ords),len(set(ords))))
print("all ordinals in range:", min(ords)>=0 and max(ords)<len(names))
print()
addrs=[0x82CBB560,0x82CC6280,0x82A7E680,0x82465EF8,0x824E6E94,0x82C06CB4,0x82A7E69C,0x82449720,0x82A7C7F0,0x82A7C8E0,0x82C010E4,0x82C07088,0x82A7D44C]
for a in addrs:
    r=resolve(ents,names,a)
    if r[0]=="EXACT":
        print("0x%08X EXACT  entry[%d] guest=0x%08X ord=%d host=%s"%(a,r[1],r[2],r[3],r[4]))
    else:
        print("0x%08X IN-0x%08X +0x%x ord=%d host=%s  span_end=0x%08X"%(a,r[2],a-r[2],r[3],r[4],r[5]))
print()
try:
    v2,c2,e2=load(BIG)
    print("gen blob: ver=%d entries=%d"%(v2,c2))
    for a in [0x82CBB560,0x82CC6280,0x82A7E680]:
        r=resolve(e2,names,a)
        print("  0x%08X -> %s entry[%d] ord=%d host=%s"%(a,r[0],r[1],r[3],r[4]))
except Exception as e:
    print("gen blob:", e)