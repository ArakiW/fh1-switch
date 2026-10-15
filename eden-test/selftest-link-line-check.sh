#!/bin/bash
# Verify the link-line name extraction against the REAL link-trace.sh.
# The previous version reported 22 false "COMPILED_NOT_LINKED" because it only looked
# at the --start-group block, while $OBJS is built from $REBUILD via ${entry%%:*}.
# SELF-CHECK: assert a known $REBUILD-sourced name IS seen, and a name that appears
# nowhere in the script is NOT.
set -u
S=/work/.local/pinyon-shift/.local/generated/ladder/link-trace.sh

LINK_LINE=$(sed -n '/-Wl,--start-group/,/-Wl,--end-group/p' "$S")
REBUILD_NAMES=$(sed -n '/^REBUILD="/,/"/p' "$S" | sed 's/^REBUILD="//' \
  | tr -d '"' | tr ' \t' '\n\n' | grep ':' | sed 's/:.*//' | sed 's/\.o$//')
LINKED_NAMES=$(
  { printf '%s\n' "$REBUILD_NAMES"
    printf '%s' "$LINK_LINE" | grep -oE '\$OUT/[a-zA-Z0-9_.-]+\.o' | sed 's#\$OUT/##; s/\.o$//'
  } | sort -u
)

echo "REBUILD-derived names: $(printf '%s\n' "$REBUILD_NAMES" | grep -c .)"
echo "total link-input names: $(printf '%s\n' "$LINKED_NAMES" | grep -c .)"
echo ""
BUILD_TUS="system_runtime_marks system_xmemory_marks core_memory_posix_switch
 core_mman_switch core_filesystem_posix host_path_device
 core_mapped_memory_posix system_xex_module system_user_module
 filesystem_host_path_entry system_kernel_state system_xthread system_xthread_switch
 system_xmodule system_xobject system_util_object_table system_xdbf_utils
 kernel_xboxkrnl_memory kernel_xboxkrnl_threading kernel_crt_threading
 system_thread_state main hostptr_scan handle_census waiter_search guest_gap
 kHostTable kHostTable_xmedia kHostTable_speech module_registry
 filesystem_devices_null_file"
echo "=== the full BUILD_TUS list ($(echo $BUILD_TUS | wc -w) names) must all be link inputs ==="
miss=0
for f in $BUILD_TUS; do
  if printf '%s\n' "$LINKED_NAMES" | grep -qx "$f"; then
    printf '  ok       %s\n' "$f"
  else
    printf '  MISSING  %s\n' "$f"; miss=$((miss+1))
  fi
done
echo ""
echo "=== negative control: a name that is nowhere in the script ==="
if printf '%s\n' "$LINKED_NAMES" | grep -qx 'this_object_does_not_exist'; then
  echo "  SELFTEST FAIL: fabricated name matched"; exit 1
fi
echo "  rejected as required"
echo ""
# Assert the first extracted name specifically.  Without the sed that strips the
# REBUILD=" prefix, `tr -d '"'` glues the assignment name onto it and the result is
# "REBUILD=system_runtime_marks" -- which dropped exactly 1 of 31 names, so 30 passed
# and 1 failed and the whole thing looked like a real defect rather than a parser bug.
first=$(printf '%s\n' "$REBUILD_NAMES" | grep -v '^$' | head -1)
echo "=== first extracted name (assignment prefix must be stripped) ==="
printf '  [%s]\n' "$first"
if [ "$first" != "system_runtime_marks" ]; then
  echo "  SELFTEST FAIL: first name is not system_runtime_marks"; exit 1
fi
echo "  ok: assignment prefix is stripped"

echo ""
echo "=== negative control: a name that is nowhere in the script ==="
if printf '%s\n' "$LINKED_NAMES" | grep -qx 'this_object_does_not_exist'; then
  echo "  SELFTEST FAIL: fabricated name matched"; exit 1
fi
echo "  rejected as required"

echo ""
echo "=== positive control: a REBUILD-only name (never on the start-group line) ==="
only_rebuild=$(printf '%s\n' "$REBUILD_NAMES" | grep -v '^$' | head -1)
if printf '%s' "$LINK_LINE" | grep -qF "\$OUT/$only_rebuild.o"; then
  echo "  SELFTEST FAIL: '$only_rebuild' is on the start-group line too; wrong control"
  exit 1
fi
if printf '%s\n' "$LINKED_NAMES" | grep -qx "$only_rebuild"; then
  echo "  ok: '$only_rebuild' is recognised as a link input via the REBUILD path alone"
else
  echo "  SELFTEST FAIL: REBUILD-only name '$only_rebuild' was not seen"; exit 1
fi
echo ""
if [ "$miss" -ne 0 ]; then echo "SELFTEST FAIL: $miss real TUs unaccounted for"; exit 1; fi
echo "SELFTEST PASS: all $(echo $BUILD_TUS | wc -w) TUs resolved, prefix stripped, fabricated name rejected, REBUILD-only path exercised"
