#!/usr/bin/env bash
# Why do pinyon_host + m3 crash before consoleInit, while fh1test1 boots?
# Inspect everything that executes BEFORE main: static ctors, init_array,
# TLS, and what m3's main() does before its first printf.
set -uo pipefail
export DEVKITPRO=/opt/devkitpro
export PATH=$DEVKITPRO/devkitA64/bin:$DEVKITPRO/tools/bin:$PATH

inspect() {
  local elf="$1" label="$2"
  echo ""
  echo "=============== $label ==============="
  echo "  $elf"
  if [ ! -f "$elf" ]; then echo "  (missing)"; return; fi
  aarch64-none-elf-readelf -h "$elf" | grep -E "Machine|Type|Entry" | sed 's/^/    /'
  echo "  --- sections that run before main ---"
  aarch64-none-elf-readelf -S "$elf" | grep -E 'init_array|ctors|preinit|\.tdata|\.tbss|\.init ' | sed 's/^/    /'
  echo "  --- init_array content (address -> symbol) ---"
  aarch64-none-elf-nm "$elf" | grep -iE 'd __frame_dummy_init|__init_array|global_ctor|_GLOBAL__sub' | sed 's/^/    /'
  echo "  --- does anything reference pthread / TLS access? ---"
  aarch64-none-elf-nm "$elf" | grep -icE 'pthread|__aeabi_read_tp|tls_get_addr' | sed 's/^/    pthread+tp refs: /'
  aarch64-none-elf-nm "$elf" | grep -oE '\b(pthread_[a-z_]+|__aeabi_read_tp|__tls_get_addr)\b' | sort -u | sed 's/^/    /'
  echo "  --- dynamic ---"
  aarch64-none-elf-readelf -d "$elf" 2>/dev/null | grep -E 'NEEDED|INIT|FINI|RELA|REL' | sed 's/^/    /'
}

inspect /work/sp/hello-switch/build/fh1test1.elf            "fh1test1.elf  (BOOTS OK)"
inspect /work/sp/host/build/pinyon_host.elf                "pinyon_host.elf (CRASHES)"
inspect /work/m3/m3-proven.elf                             "m3-proven.elf (CRASHES)"

echo ""
echo "=============== m3 main(): what runs before graphicsInitialize? ==============="
sed -n '150,220p' /work/m3/source/fh1_shader_test.cpp

echo ""
echo "=============== pinyon_host: init_sockets / weak overrides ==============="
sed -n '1,130p' /work/sp/host/source/main.c | grep -nE '__attribute__|weak|pread|pwrite|openat|socketInitialize|static |^[a-z].*\(' | head -40
