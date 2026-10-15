#!/bin/bash
# `lwz r7,1424(r31)` is the RegionSize* out-parameter of every NtAllocateVirtualMemory
# call site.  What does the guest DO with that size afterwards?  This is the question
# the reserve/commit experiment failed to answer.
set -u
GEN=/work/.local/pinyon-shift/.local/generated/default
show() {  # $1=file $2=line
  local f="$GEN/pinyon_shift_recomp.$1.cpp" ln="$2"
  echo "--- recomp.$1.cpp:$ln ---"
  local st=$((ln+1)) en=$((ln+26))
  sed -n "${st},${en}p" "$f" | sed 's/^/    /'
}
echo "############ sub_82A71250 (3 sites) ############"
show 87 18487
show 87 18525
echo ""
echo "############ sub_82A70338 (3 sites) ############"
show 65 18739
show 65 18814
echo ""
echo "############ sub_830ED170 (1 site, passes li r7,0 = NULL RegionSize*) ############"
show 57 38057
