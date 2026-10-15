import re, collections
p=r"E:\AI\FH1_SWITCH\eden-test\runs\hostptr-20261003-174548\fh1_trace.log"
L=open(p,"r",encoding="utf-8",errors="replace").read().splitlines()
pre=collections.Counter()
for ln in L:
    s=ln.strip()
    if not s: continue
    k=re.split(r"[\s:=]",s)[0]
    pre[k]+=1
print("== trace log: line-type histogram (top 22) ==")
for k,v in pre.most_common(22): print("   %6d  %s"%(v,k))
print()
print("== XT Execute (thread creation) lines ==")
for ln in L:
    if "XT Execute" in ln: print("   "+ln.strip())
print()
print("== module.load.result lines ==")
for ln in L:
    if "module.load.result" in ln: print("   "+ln.strip())
print()
print("== NtCreateSemaphore / NtCreateEvent call sites ==")
c=collections.Counter()
for ln in L:
    m=re.search(r"NtCreate(Semaphore|Event): from lr=(\S+)",ln)
    if m: c[(m.group(1),m.group(2))]+=1
for k,v in c.most_common(): print("   %-14s lr=%s  x%d"%(k[0],k[1],v))
print()
print("== last 30 NON-'alive' lines, in file order (with their line numbers) ==")
idx=[i for i,ln in enumerate(L) if not ln.strip().startswith("alive")]
for i in idx[-30:]: print("   L%-5d %s"%(i+1,L[i].strip()[:170]))
print()
al=[ln for ln in L if ln.strip().startswith("alive")]
print("== 'alive' counter: n=%d first=%s last=%s =="%(len(al),al[0],al[-1]))
# where does the alive spam start relative to other content?
first_alive=next(i for i,ln in enumerate(L) if ln.strip().startswith("alive"))
print("   first 'alive' at line %d of %d ; lines after it: %d"%(first_alive+1,len(L),len(L)-first_alive))
print("   non-alive lines after first 'alive': %d"%sum(1 for i in idx if i>=first_alive))
