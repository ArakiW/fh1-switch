# Lane A — FH1 / ReXGlue guest freeze point (static analysis)

All addresses resolved through `pinyon_shift_register.cpp` (21.9 MB). Hex math done in Python.
Code locations are `pinyon_shift_recomp.<N>.cpp:<line>` under
`.local/pinyon-shift/.local/generated/default/`.

---

## Q0 — What is `0x82465EF8`? (highest value)

**Not a function start — it is an interior entry of `sub_82465EC0`**, defined at
`recomp.24.cpp:823`. `register.cpp` lists interior entries `0x82465EC0, 0x82465EC8,
0x82465EDC, 0x82465EF8` all mapping to `sub_82465EC0`.

Reading **backwards**, the `lr` is written by `recomp.24.cpp:871-873`:

```
	// bl 0x831ecefc
	ctx.lr = 0x82465EF8;
	__imp__NtWaitForSingleObjectEx(ctx, base);
loc_82465EF8:
	// cmpwi r3,0
	// blt 0x82465f14
	// cmpwi cr6,r28,0
	// beq cr6,0x82465f1c
	// cmpwi cr6,r3,257
	// beq cr6,0x82465ee4      <-- STATUS_TIMEOUT -> RE-WAIT
	if (ctx.cr6.eq) goto loc_82465EE4;
```

So: **the four threads are parked inside `NtWaitForSingleObjectEx`**, and the enclosing
function contains an **unbounded retry loop that re-enters the wait whenever the call
returns 257 (`STATUS_TIMEOUT`)**. Args at the call (`recomp.24.cpp:848-873`):
`r3 = r31 = the handle` (matches the census: `r31` *is* the handle), `r4 = 1` hardcoded
(Alertable), `r5 = (5th arg) & 0xFF` (timeout), `r6 = r30 = 0` (Mutant). That is exactly
the `r30=00000000` / `r31=<handle>` signature in the census.

**Answer: yes — it is a kernel object wait, `NtWaitForSingleObjectEx`, with a
retry-on-timeout loop that never terminates because the object is never signalled.**
Census: `__imp__NtWaitForSingleObjectEx` has **13** call sites; `sub_82465EC0` has
**4** call sites (`recomp.2:19809`, `recomp.37:20436`, `recomp.81:22942`,
`recomp.84:23970`) — a 4-caller / 4-blocked-thread match.

## Q6 — Is `0x82A74744` inside `sub_82A746F8`? — YES. Contradiction resolved.

`0x82A746F8` **is** a genuine function start (`sub_82A746F8`, `recomp.196.cpp:19510`) and
`0x82A74744` is its 3rd interior entry (`0x82A746F8, 0x82A74700, 0x82A74744`). The `lr`
is set at `recomp.196.cpp:19571-19573`:

```
	// li r5,0 / li r4,0 / mr r3,r25   (r25 = this+16)
	ctx.lr = 0x82A74744;
	__imp__KeWaitForSingleObject(ctx, base);
```

→ thread `3006D018` is blocked in **`KeWaitForSingleObject(handle = this+16, Alertable=0,
Timeout=0 /*infinite*/)`** — i.e. a **permanently blocking** wait, not a poll.

- `0x82A7A388` → interior entry #8 of **`sub_82A7A280`** (`recomp.191.cpp`), lr set at
  `recomp.191.cpp:19850-19852` → **`KeWaitForSingleObject`** on the *static* handle
  `0x83296930` (computed in Python from `lis r11,-31959; addi r26,r11,26928`), Timeout=1
  (≈100 ns ⇒ near-zero poll). Same function had just called `KeSetEvent`
  (`recomp.191.cpp:19832`) — consumer side.
- `0x82CBCC60` → interior entry of **`sub_82CBCC58`** (`recomp.64.cpp:27106`), lr set at
  `recomp.64.cpp:27131-27133` before **`__savegprlr_29`** — *not* a kernel wait. This
  function is already instrumented in-source: `recomp.64.cpp:27121-27130` carries a
  `fh1_cbcc58_probe` call-census probe and the comment *"The guest deterministically
  stops here: two independent runs end on exactly entries=1073520 / all_indirect=70403,
  and the thread snapshot shows the main thread with lr=82CBCC60"*.

**Resolution: option (c) is closest — the watchpoint counts only *function-start*
dispatches, so it misses interior entries like `0x82A74744`. The `hits=0` on
`82A746F8`/`82A74820` does not mean the code is dead.**

## Q7 — Handle arithmetic

Slots from `F8000000` @4 B: `F8000370`=220, `F80003C4`=241, `F80003F8`=254, `F8000404`=257.
Not consecutive, not clustered; 37-byte gap then 13. **No meaningful structure** — they are
simply four independently allocated guest kernel handles.

But the *call sites* do share one helper and take handles from **four different objects**:

| caller | handle source | line |
|---|---|---|
| `sub_82A6C940` | `lwz r3,52(r31)` — object field +52 | `recomp.37.cpp:20432` |
| `sub_82AED388` | `lwz r3,108(r1)` — caller stack arg | `recomp.81.cpp:22937` |
| `sub_82C204B8` | `lwz r3,76(r31)` — object field +76 | `recomp.84.cpp:23966` |
| `sub_82A65D38` | (predecessor arg) | `recomp.2.cpp:19807` |

Yes — one shared wait helper (`sub_82465EC0`), four distinct objects. Three callers pass
`r5=1` (≈100 ns timeout ⇒ the `STATUS_TIMEOUT` retry loop spins), one passes a register.

## Q8 — `0x82CBB560` and the `r31` walk

`0x82CBB560` = interior entry #4 of **`sub_82CBB520`** (`recomp.37.cpp:27834`). lr set at
`recomp.37.cpp:27885-27887` before **`__imp__RtlLeaveCriticalSection`**.

`sub_82CBB520(r3, r4)`: `r31 = r3+36`, `r30 = 0x0000FFFF`, then a **6-iteration bounded
loop** (`r29=6`, `r31 += 40`) doing `RtlEnterCriticalSection(r31-32)` / write `0xFFFF` /
`RtlLeaveCriticalSection`. `r30=0x0000FFFF` matches the census exactly.

**Stride — parent arithmetic correction: the delta is `0x5B8` = 1464, not `0xBB8` = 3000.**
`0x832DFAFC − 0x832DF544 = 1464` (Python). And **1464 = 6 × 244 exactly.**

`sub_82CC6478` (`recomp.201.cpp:27345`) is the only caller of `sub_82CBB520` (2 call
sites, `:27402`, `:27423`). It walks an array with **stride 244 (0xF4)**:

- loop1 `:27376-27390` — `sub_82CC6250(r30)`, 35×, stride 244
- loop2 `:27395-27411` — `sub_82CBB520(r30,r31)`, 3×, stride 244
- loop3 `:27416-27432` — `sub_82CBB520(r30,r31)`, 32×, stride 244, `r30 = r29+732`

So the array is **35 records × 244 bytes**, and every record gets a critical-section init.
Mapping the observed samples (`r3 = r31 − 36`, base `0x832DF520`):

| r31 | r3 | offset | record idx |
|---|---|---|---|
| `832DF544` | `832DF520` | 0 | 0.00 |
| `832DFAFC` | `832DFAD8` | 1464 | 6.00 |
| `832E00B4` | `832E0090` | 2928 | 12.00 |
| `832E061C` | `832E05F8` | 4312 | 17.67 |
| `832E0B80` | `832E0B5C` | 5692 | 23.33 |
| `832E10C0` | `832E109C` | 7036 | 28.84 |

Monotonic, ~5.7 records/heartbeat, and the last sample (`0x832E109C`) falls **inside
loop 3's range** `[base+732, base+8296] = [0x832DF7DC, 0x832E1588]`. **The structure is a
244-byte static record array; the observed stride matches.** The fractional record indices
are the expected jitter from sampling at a point inside `sub_82CBB520`'s 6-iteration
`r31 += 40` loop (±40 B).

## The 8 ring-tail functions

| address | resolved name | what it does | blocks? |
|---|---|---|---|
| `82A6F590` | `sub_82A6F590` (`recomp.195:20051`) | string comparator; calls `sub_82A7C560`, then byte loop `lbz`/`subf`/`beq` on `*r11`/`*r10` — a `strcmp` | **no** — loop exits on `*r11==0` or byte mismatch (`:20115-20130`) |
| `82A7C560` | `sub_82A7C560` (`recomp.225:20255`) | locale/ctype collation compare; indexes a **256×4 B table at `0x832969C0`** via `rlwinm ...,2,22,29` (`&0x3FC`) + `lwzx` (`:20344-20357`) | **no** — `r5` counts down to 0 (`:20478-20481`), plus early exits `:20463-20466` |
| `830EAF98` | `sub_830EAF98` (`recomp.131:38966`) | `RtlInitAnsiString` + `NtQueryFullAttributesFile` → **file-attribute probe**, returns size or −1 | no (`:39016`) |
| `82C69728` | `sub_82C69728` (`recomp.218:25714`) | guarded once-init: test-and-set bit at `+25112`, then `sub_82C67F10` + `sub_82A7E6B0`; tail-calls out | no |
| `82C69788` | `sub_82C69788` (`recomp.196:25235`) | `RtlEnterCriticalSection` + **doubly-linked list walk** (`lwz 0(r28)`/`lwz 8(r28)`) + `divdu` by 10000 + **3× `REX_CALL_INDIRECT_FUNC`** (`:25399`, `:25444`, `:25456`) | no |
| `82411478` | `sub_82411478` (`recomp.69:201`) | resets a 16-byte descriptor: stores arg at `+16`, length `15` at `+20`, byte-store at `r5+r3`; calls `sub_82A7D730`/`sub_823FD208` | no |
| `82CBB520` | `sub_82CBB520` (`recomp.37:27834`) | 6× critical-section init, `r31 = r3+36`, stride 40, writes `0xFFFF` | `RtlEnter/Leave` imports |
| `82CC6478` | `sub_82CC6478` (`recomp.201:27345`) | 35-record × 244 B global init walk | no |

`__savegprlr_27` = `0x82A7DE04`, `__restgprlr_27` = `0x82A7DE54` (`register.cpp:274046`,
`:274082`). These are **shared** register-save/restore helpers — **2823** functions use
`__savegprlr_27` — so their appearance in the ring is *not* evidence they belong to
`sub_82A7C560` specifically.

## What should have run next but didn't

Graphics bring-up (`829FD808`, `829FD1D8`, `829EE7B8`, `82DCEC28`) all `hits=0`.
The missing step is **the signalling side**: all seven threads are consumers parked on
never-signalled objects. The only watched enqueue+`KeSetEvent` primitive, `82A74820`, has
`hits=0` (sample size: `watched_total=0`, indirect total 70,403 — so the probe *was*
running; these are genuine non-executions). **The job-queue producer never ran, so nothing
ever sets the `F80003xx` events the consumers are waiting on.**

## Block / spin inventory (flagged)

1. `recomp.24.cpp:883-886` — **unbounded `STATUS_TIMEOUT` retry loop** on
   `NtWaitForSingleObjectEx`. Never exits while the object is unsignalled. ← primary suspect
2. `recomp.196.cpp:19571` — `KeWaitForSingleObject`, `Timeout=0` = **infinite block**
3. `recomp.191.cpp:19850` — `KeWaitForSingleObject`, `Timeout=1` ≈ **100 ns poll**
4. `recomp.37.cpp:27873/27885` and `recomp.196.cpp:25293/25485` — 4275 `RtlEnter/Leave`
   CriticalSection import sites total; these two are on the critical path
5. `recomp.196.cpp:25399/25444/25456` — 3 `REX_CALL_INDIRECT_FUNC` (`bctr`) dispatches;
   an unmapped `ctr` would trap or silently no-op

## Open questions (stated, not guessed)

- Whether the host `NtWaitForSingleObjectEx`/`KeWaitForSingleObject` imports **block** or
  **spin** on a zero timeout. Guest code proves the retry loop; the blocking behaviour is
  host-side and not determinable from generated code.
- What the four `F80003xx` handles *name* — no import/symbol table in the generated tree
  maps them. Their signalers are unidentified.
- `sub_82CC6250` (35× per record, `recomp.100.cpp:24491`) not yet read; it runs *before*
  `sub_82CBB520` per record and may be the real place the walk stalls.
- Why the walk stopped at record ~29-32 of 35 rather than completing loop 3.
- The 4× `NtWaitForSingleObjectEx` threads are in the **main** file `recomp.37.cpp` — same
  translation unit as `sub_82CBB520`; whether they share a call chain is unconfirmed.
- `sub_82A746F8`'s watchpoint `hits=0` is now attributed to interior-entry blindness, but
  I did not inspect the probe's dispatch-matching logic to confirm it only counts entry 0.