#!/bin/bash
# Is the guest's job dispatch going through XamTask* ?  Those were reported to still be
# upstream stubs (TODO(gibbed), *handle_ptr = 12345).  If so, the "producer" for the
# drainer event cannot exist, and the whole 6-thread wait is explained by a stub
# rather than by a missing vtable.
set -u
SDK=/work/.local/pinyon-shift/.local/rexglue
T=/work/tools/Eden-Windows-v0.2.1-pgo/user/sdmc

echo "=== xam_task.cpp: how big is it, and what does it contain? ==="
f="$SDK/src/kernel/xam/xam_task.cpp"
ls -l "$f"
echo "--- exported names ---"
grep -nE 'REX_EXPORT|TODO\(gibbed\)|12345' "$f" | head -40
echo ""
echo "--- total lines / count of REX_EXPORT ---"
wc -l "$f"
grep -c 'REX_EXPORT' "$f"
echo ""
echo "=== how many XamTask* symbols does the guest import? (fh1_imports.log) ==="
if [ -s "$T/fh1_imports.log" ]; then
  grep -oE '__imp__Xam[A-Za-z0-9_]+' "$T/fh1_imports.log" | sort | uniq -c | sort -rn | head -25
  echo ""
  echo "--- total distinct Xam* imports ---"
  grep -oE '__imp__Xam[A-Za-z0-9_]+' "$T/fh1_imports.log" | sort -u | wc -l
else
  echo "  (no imports log yet)"
fi
echo ""
echo "=== are they called or just resolved?  Count in the import log by name ==="
for s in XamTaskSchedule XamTaskCloseHandle XamTaskGetStatus XamTaskTerminate; do
  n=$(grep -c "__imp__$s" "$T/fh1_imports.log" 2>/dev/null || echo 0)
  echo "  $s : $n"
done
