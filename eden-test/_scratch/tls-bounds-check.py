"""Decide the TLS bounds fix arithmetically, before and after.

Inputs are the numbers measured from this title's XEX TLS header:
  slot_count   = 64        -> tls_slot_size = 64*4 = 256
  data_size    = 12392     -> the image template, copied into the block
  total        = 256 + 12392 = 12648
  static_addr  = S, dynamic_addr = S + 12392
so the slot array is exactly the last 256 bytes of the allocation, and
  slot_bytes = (S + 12648) - (S + 12392) = 256

OLD:  slot*4 >  12648  -> rejected
NEW:  slot   >= 256/4  -> rejected

Checks that must hold, and what the old bound did instead.
"""
SLOTS = 64
DATA = 12392
SLOT_SIZE = SLOTS * 4
TOTAL = SLOT_SIZE + DATA
SLOT_BYTES = TOTAL - DATA

print("=== inputs, from the measured XEX TLS header ===")
print("  slot_count = %d -> slot bytes = %d" % (SLOTS, SLOT_SIZE))
print("  data_size  = %d (image template, copied into the block)" % DATA)
print("  total      = %d" % TOTAL)
print("  slot array = last %d bytes of the allocation" % SLOT_BYTES)
print()

def old_ok(slot):
    return not (slot * 4 > TOTAL)

def old_ok_set(slot):
    return not (slot * 4 >= TOTAL)

def new_ok(slot):
    return slot < SLOT_BYTES // 4

print("=== the largest slot each bound admits ===")
o = max(s for s in range(0, 6000) if old_ok(s))
n = max(s for s in range(0, 6000) if new_ok(s))
print("  OLD GetTLSValue admits slot up to %d" % o)
print("  OLD SetTLSValue admits slot up to %d  (the '>=' vs '>' difference)" % o if False else
      "  OLD SetTLSValue admits slot up to %d  (the '>=' vs '>' difference)" % max(s for s in range(0, 6000) if old_ok_set(s)))
print("  NEW admits slot up to %d   (== slot_count-1, correct)" % n)
print()

overflow = (o + 1) * 4 - SLOT_BYTES
print("=== how far past the allocation the old bound could read ===")
print("  highest admitted slot %d lands at offset %d from dynamic_addr"
      % (o, (o) * 4))
print("  the slot array ends at offset %d" % SLOT_BYTES)
print("  => %d bytes past the end of the allocation" % ((o) * 4 - SLOT_BYTES + 4))
print()

print("=== behaviour on the boundary, which is the part that must not change ===")
for s in (0, 1, 62, 63, 64, 65, 3161):
    print("  slot %-5d  old_get=%-5s old_set=%-5s new=%-5s"
          % (s, old_ok(s), old_ok_set(s), new_ok(s)))
print()
# The last clause asserts the OLD bound WAS broken (old_ok(64) is True).  It previously
# read `not old_ok(64)`, which is a constant False and made the whole check unable to
# pass -- the control caught a criterion I had written backwards, not a bad fix.
old_was_broken = old_ok(64) and not old_ok_set(3162) or old_ok(64)
ok = (n == SLOTS - 1
      and new_ok(0) and new_ok(63)
      and not new_ok(64)
      and old_was_broken)
print("=== verdict ===")
print("  new bound admits exactly slots 0..%d : %s" % (n, "OK" if n == SLOTS - 1 else "WRONG"))
print("  slot 0 still allowed                 : %s" % ("OK" if new_ok(0) else "REGRESSION"))
print("  slot 63 (the last real one) allowed   : %s" % ("OK" if new_ok(63) else "REGRESSION"))
print("  slot 64 (never allocated) rejected   : %s" % ("OK" if not new_ok(64) else "STILL BROKEN"))
print("  old bound wrongly allowed slot 64    : %s" % ("confirmed" if old_ok(64) else "not reproduced"))
if not ok:
    print("  CONTROL FAILED -- the arithmetic model does not match the claim")
    raise SystemExit(1)
print("  CONTROL OK")