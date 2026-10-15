# Lane D — critical-section hypothesis audit

Scope: re-run and audit the existing CS tooling, independently re-check the `enter-leave = 1`
claim, and explain the `owner=00000000` and `NOT HELD` fields.
**No builds, no emulator, no project files modified.** Scratch files written by this lane:
`laneD-verify.py`, `laneD-verify2.py`, `laneD-verify3.py`, `laneD-verify4.py`, `laneD-verify5.py`,
this report.

Runs analysed:
- newest `runs/guestaddr-20261007-20261007-132304/`
- older  `runs/lastwin-20261007-20261007-123225/`

---

## 0. Bottom line

**The critical section is not what stopped the game.** The hypothesis "a permanently held
critical section deadlocks FH1" is **FALSIFIED**, and it was already in a weak state before
this audit: no contention was ever measured, and the arithmetic that produced `diff = 1` is
a torn, non-atomic snapshot.

Three independent reasons, all CONFIRMED:
1. `g_cs_blocked == 0` and no `BLOCKED` note → no guest thread ever parked on a section.
2. `g_cs_leave_unheld == 0` and no `NOT HELD` warning → every leave matched a held section.
3. `diff` is **not** a stable 1. It takes the values **{-2, 0, 1, 2, 3}** across 86 snapshots,
   including **nine zeros**. A leak cannot un-leak.

---

## 1. Question 3 — is `diff = 1` meaningful? **No.**

### 1.1 The premise in the original analysis is factually wrong

Claim under audit: "`diff = 1` at every snapshot, across three independent snapshots."

Actual parse of `fh1_imports.log` (86 Enter / 86 Leave snapshots, 4,950 `TOTAL` rows):

| run | diff values seen | count==0 | count==1 | negatives | max Enter |
|---|---|---|---|---|---|
| guestaddr (newest) | `[-2, 0, 1, 2, 3]` | 9 | 74 | `[-2]` | 36,674 |
| lastwin (older)  | `[-5, -1, 0, 1, 2]` | 7 | 73 | `[-1, -1, -5]` | 36,674 |

Earliest snapshots, in file order (newest run):

```
line      E       L    diff
   266      32      32     0
   537      73      73     0
   808     108     108     0
  1079     143     143     0
  1350     177     177     0
  1621     210     210     0
  1892     338     338     0
  2173    7751    7751     0     <- 8 consecutive zeros
  2455   12499   12501    -2     <- NEGATIVE
  2737   18843   18843     0
  3023   18882   18881     1     <- diff becomes 1 here
  3326   23215   23212     3
  4235   36628   36626     2
  4543   36674   36673     1     <- last moving value
```

**`diff = 1` is not an invariant of the run.** It is 0 for the first 7 snapshots, goes
negative, reaches 3, then settles at 1. The premise as written does not hold.

### 1.2 A negative diff is impossible for a matched-pair nesting — and that is the tell

`E` = calls to `RtlEnterCriticalSection`, `L` = calls to `RtlLeaveCriticalSection`. If every
leave were matched by an enter, `L <= E` always. The run produced `L - E = +2` and, in the
older run, `+5`. That is only possible if the two numbers are not read from the same instant.

They are not. The emitter is `projects/nro-slimming/src/fh1_switch_main_extdata.cpp`:

- `dump_import_totals()` — `fh1_switch_main_extdata.cpp:1691-1708` — walks
  `g_import_counts[i]` for `i` in `0..name_count` and `snprintf`s each one, one at a time,
  with a `write(2)` per line (`:1701-1706`). **No snapshot barrier, no lock, no atomic pair.**
- Registration order puts Enter before Leave (log lines 266 then 267), so **E is read
  strictly before L** inside every snapshot.
- `fh1_import_note()` — `:1651-1672` — increments the counters on the guest's own thread.

So a balanced Enter+Leave pair that completes *between* the read of E and the read of L is
counted in L but not in E → **`diff = -1`**. Two such pairs → **`diff = -2`**, which is
exactly what was observed at log line 2455 and `+5` in the older run.

**The diff is not a "sections held" quantity. It is a race-window measurement whose sign
depends on read order.** CONFIRMED.

### 1.3 The counters are frozen, and that dominates everything

From log line **4865** onward, all 64 import counters are **bit-identical for 70 consecutive
snapshots** (~24,000 lines) to end of file, in both runs. `RtlInitializeCriticalSectionAndSpinCount`
froze at 482 at the same moment. Nothing the guest does is being counted any more.

So the final `36674 / 36673` is a **frozen snapshot of a stopped process**, not a live
reading. "The guest holds one section right now" cannot be asserted from it — nothing is
executing to hold or release anything.

### 1.4 Could `diff = 1` be a permanent, by-design artifact? Yes — and it is more parsimonious

Tightest honest statement:

> **`diff = 1` is consistent with (i) a genuine unmatched acquire, (ii) a torn read straddling
> one in-flight Enter, and (iii) a thread that took a lock and never released it while looping
> elsewhere. It does not distinguish them. Combined with `blocked = 0`, it cannot mean a
> deadlock: a deadlocked section requires a *waiter*, and there were none.**

Point (iii) deserves emphasis. The parent's finding is that four guest threads sit in an
unbounded retry loop around `__imp__NtWaitForSingleObjectEx`. A thread that takes a section
and then spins forever in `NtWaitForSingleObjectEx` **does** hold that section for the rest of
the session, **does** produce `E - L = 1`, and **does** produce exactly the observed
zero-contention signature — because nobody ever asks for that section again.

**So `diff = 1` is fully explained without any deadlock.** CONFIRMED as the parsimonious
reading. It is a *symptom* of a thread that stopped making progress, not a cause.

### 1.5 The successful `RtlTryEnterCriticalSection` does NOT explain the `__imp__` diff

Parent asked specifically. It is a separate export and a separate counter:
`__imp__RtlTryEnterCriticalSection` has `TOTAL 1` (log line 4602 etc.). It is counted in
neither `E` nor `L`. **So the one successful TryEnter is invisible to the `E-L` arithmetic
and cannot be its cause.** CONFIRMED.

It *is* a genuinely unpaired acquire at `xboxkrnl_rtl.cpp:617-620` (`state.owner = me;
state.depth = 1;` with no matching leave required by the call site) — but that is a separate
section from whatever `E-L` is measuring.

---

## 2. Question 4 — `owner=00000000`

**Verdict: CORRECT. Not a bug, not a never-written field, not a wrong-moment read.**
(Parent reached the same conclusion; independently confirmed.)

`CsNote("SAMPLE", cs.guest_address(), state.owner, me)` — `xboxkrnl_rtl.cpp:587` — sits inside
the `else` at `:575`, which is the `state.owner == 0` arm of the `if (state.owner != 0)` test
at `:566`. The note is **only reachable when `state.owner == 0`**. Ownership is not assigned
until `:591` (`state.owner = me`), *after* the note.

So `owner=00000000` on every `CS SAMPLE` line is the **defining precondition of the line**, a
tautology. It carries zero information about held sections and must never be read as
evidence either way. CONFIRMED.

`state.owner` *is* written — `:398` (Reset), `:591` and `:617` (acquire), `:649` (release).
The field exists and is live; it is simply always zero at the one instant the sampler looks.

**Residual sampling caveat (real, but not load-bearing):** the last sample is `enter=28671`
while the run reached 36,674 — **8,003 enters (21.8%) unsampled**, and the sample due at
`enter=32767` never appears even though 36,674 > 32,768. Cause: `kCsSampleStride = 4096`
(`:486`) gates only the **uncontended** branch (`:586`); re-entrant enters (`:562-564`) and
contended enters (`:566-574`) emit nothing. Both runs show the identical gap. This does not
weaken the `blocked = 0` argument, because `g_cs_blocked` (`:568`) increments on **every**
contended enter regardless of sampling — it is not sampled.

---

## 3. Question 2 — the `NOT HELD` warning at 0 hits

`RtlLeaveCriticalSection_entry:634-641`:

```cpp
if (state.owner != me) {
  REXSYS_WARN("RtlLeaveCriticalSection: NOT HELD cs={:08X} ...", ...);   // :635
  g_cs_leave_unheld.fetch_add(1, ...);                                   // :638
  CsNote("LEAVE-UNHELD", ...);                                           // :639
  return;
}
```

The condition is `state.owner != me`, which is true both when the section is **held by
someone else** and when it is **free** (`owner == 0`). So 0 hits rules out **both**.

Verified 0 hits, with positive control:
- `fh1_critsec.log` read = 1,990 bytes, contains **18** `CS SAMPLE` lines (proves the file
  and the `CsLogf` channel were read), and 0 × `NOT HELD`, 0 × `LEAVE-UNHELD`,
  0 × `BLOCKED`, 0 × `TRY-FAIL`.
- Across **all 369 files in `eden-test/runs/`**, zero occurrences of `NOT HELD`,
  `LEAVE-UNHELD`, `BLOCKED`, `TRY-FAIL`.
- Corroborated by the counter printed on every one of the 18 samples:
  `blocked=0 tryfail=0 leave_unheld=0` (final line: `reentrant=439 tryfail=0 blocked=0 leave_unheld=0`).

**What it rules in:** every `RtlLeaveCriticalSection` in the run found the section owned by
itself — the well-formed result. There is no unmatched leave, no double-release, no
cross-thread release.

**What it rules out:** nothing about *enters* that were never matched. A leak is an
enter-without-leave; `NOT HELD` is a leave-without-enter. Different direction. It is
**compatible with** a leaked section and therefore does not exonerate one — but paired with
`blocked = 0` it makes a leak *harmless*, because nothing ever contends for it.

Answering the parent's question directly: **0 hits is the healthy result, and it is neutral on
the leak question.** The `blocked = 0` finding is what closes the case.

---

## 4. Question 1 — audit of the three existing scripts

### 4.1 `eden-test/_scratch/critsec-ratio.py` — **does NOT survive**

Re-run on both runs; exits 0 both times. It prints, for both runs, *bit-identical* numbers.

**What it computes:** takes `max` per symbol over all `TOTAL` lines, then prints `E`, `L`,
`I = I1+I2`, `E-L`, `E-I`, and `E/65536`.

**Defects found:**

- **D1 — wrong hypothesis, and its headline number is a category error.** It computes `E - I`
  ("enters on NEVER-initialised", 36,164 = 98.6%). `E` is *calls*, `I` is *sections ever
  initialised*. These have **different units** — calls vs. distinct objects. Subtracting them
  is meaningless as stated, and the "98.6% of enters" framing silently converts a units error
  into a percentage of a different quantity. This is the classic "comparing quantities with
  different units" failure.
- **D2 — hard-coded, unsourced domain constants.** `TABLE = 65536` and the `sub_82410630`
  `index*40 + base + 4` story (docstring `:16-21`) are asserted, not derived here. The script
  prints `E/65536 = 55.96%`, which is arithmetic on a constant nothing in the log confirms.
- **D3 — false positive control.** Lines 58-63: when `E <= L` the script prints
  `"CONTROL FAILED"` and then **immediately** `"CONTROL OK"` on the next line, and continues
  with exit code 0. A reader scanning output sees "CONTROL OK" and misses the failure.
- **D4 — `best[name] = max(...)` discards snapshot history**, which is exactly the information
  needed to distinguish a live reading from a frozen one. It cannot see the 9 zeros or the
  `-2`.
- **D5 — default path points at a stale run** (`runs/gfx-20261005-225442/...`, `:31-32`).
- **D6 — no check that counters are still moving.** The single most important fact in this
  data (everything froze at line 4865) is invisible to the script.

**Verdict: FAILS.** Its `E-L = 1` line is the same torn number as §1, laundered through a
"CONTROL OK" banner, and its main analytical claim (`E-I`) is a units error. Do not cite it.

### 4.2 `eden-test/_scratch/find-critsec-users.py` — **stands, but is out of scope now**

Targets three addresses (`0x833169D8`, `0x83296E20`, `0x40000618`) read out of an **older**
`fh1_critsec.log` (its docstring `:4-7` says "10 samples in 100 s"; the current log has 18
samples and 9 distinct `cs=` values). It searches the generated recomp TUs for a `lis`+`addi`
pair materialising each address, with a genuine positive control (`CONTROL = 0x83440000`,
`:110-117`) that aborts if the extractor is broken.

**Merits:** it correctly documents that the recompiler **pre-shifts** `lis` (`:9-14`) and
searches both signed forms — a real trap it learned from. The positive control is genuine and
fails loudly. Sampling/`[:14]` output cap (`:102-105`) is *display-only* and it prints the
true remainder count, so it drops no data silently.

**Defects:**
- Hard-codes `GEN` and `TARGETS` — no CLI args, so it always analyses the older run's
  addresses against whatever recomp tree is current. **Stale pairing by construction.**
- `RE_ADDR_USE` (`:35`) is defined and **never used** — dead code, and the "direct use in an
  lwz/stwx operand" case is only half-implemented (it matches bare literals only).
- `CONTROL = 0x83440000` is positively controlled by *memory of a past session* (`:29`), not
  re-established here.
- **Performance (observed, not theoretical).** Re-run against the real tree: it scanned
  **233 recomp TUs**, then the **positive control PASSED** — `0x83440000` returned 14 shown +
  **1,283 more = 1,297 hits**, and it printed `CONTROL OK -- the extractor works`. That
  independently re-validates the search form against the current tree, which is the one thing
  this script is genuinely good for.
  It was then **killed during the first target (`0x833169D8`)**, exit `-1`, ~7 min. Cause is
  the enclosing-function search (`:62-66`, `:89-93`): for every matching `RE_EMIT` it re-runs
  `FUNC.finditer(txt)` from offset 0, i.e. O(emits × functions) **per address**, across 233
  large TUs. Fixable by bisecting on precomputed function starts, but that is not this audit's
  job.

**Verdict: METHOD SURVIVES, TARGETS ARE STALE.** The extractor logic is sound and its control
is honest. But it is answering a question about a queue the parent has now shown was never
entered (`hits=0`), so its result is moot regardless. **Do not re-run for this hypothesis.**

### 4.3 `eden-test/ladder-facade/derisk-critsec.sh` — **does NOT survive as evidence; was never evidence**

This is a **build gate**, not an analysis. It compiles `xobject.cpp` and `xboxkrnl_rtl.cpp`
for aarch64 with `-w`, then `nm -C` the object and check four `_entry` symbols are defined,
plus prints `object size`. It exists to de-risk a build before a full run.

**Defects:**
- It requires the Docker build env (`$SDK=/work/.local/pinyon-shift/.local/rexglue`,
  `:22`) and `aarch64-none-elf-g++`. **In this environment the long-lived containers do not
  have `/work`** — verified: `v73b`, `v36w`, `v35w`, `v32w` are all a *different project*
  (`csgo-psv`, bind-mounted `E:\AI\cspsv\...`), and `/work` does not exist in any of them.
  I did **not** run it. It cannot run here without `--rm -v E:\AI\FH1_SWITCH:/work`.
- It has **no positive control on the compiler itself** — if `aarch64-none-elf-g++` is
  missing, `rc!=0` and the script reports DE-RISK FAILED, which reads like a code problem
  rather than a missing toolchain.
- `grep -cE 'error:|warning:'` (`:48`) treats **any** warning as failure, but the compile
  already passes `-w`. Warnings here would only come from the command line itself, so this
  check is close to inert.
- The `ResetCriticalSection|MirrorCriticalSection|GuestCriticalSection` loop (`:92-94`) prints
  "0 symbol hit(s)" as an *acceptable* result with the comment that they get inlined — fine,
  but it prints a zero that looks like a finding.
- Its header comment (`:11-18`) is **stale**: it describes the *previous* design ("the old
  code locked by doing arithmetic on the guest's own lock_count"). The current host-side
  table is at `:373-411`. The comment is not evidence about the current binary.

**Verdict: NOT EVIDENCE for any claim about the freeze.** It can only ever say "this compiles
and exports four symbols". It says nothing about enters, leaves, ownership, or deadlock. Its
own comments should not be quoted as findings.

---

## 5. Cross-check: are the two runs independent evidence? **No.**

`guestaddr-.../fh1_critsec.log` and `lastwin-.../fh1_critsec.log` are **byte-identical**
(SHA-1 `d6fd3459b4cfc845`, 1,990 bytes each). All **64 of 64** import symbols have **identical**
final totals across the two runs. The guest is deterministic and both runs freeze at the same
point.

So "three independent snapshots" is really **one** deterministic trajectory observed 86 times.
Any claim of the form "it happened again in another run" has no independent support here. Worth
recording so later rounds do not mistake repetition for corroboration.

---

## 6. The three scripts' relationship to the `Unmapped Read` noise

None of the three scripts reads `eden_log.*.txt`, so none of them treats the 3,709
`Unmapped Read` lines as guest signal. **No defect to flag on that axis.** The self-inflicted
heartbeat probe behaviour is documented at `xboxkrnl_rtl.cpp:525-533` and is consistent with
the observed freeze-then-95s-of-probe-noise pattern; it does not touch the CS conclusion.

---

## 7. Cheapest next probe

**The critical-section line of inquiry should be closed, not instrumented further.** Its own
counters falsify it. If a leaked section must still be identified for completeness, the
smallest change that would settle it:

Add a per-address high-water mark of `state.depth` inside `CriticalSectionFor`'s
`GuestCriticalSection` (`xboxkrnl_rtl.cpp:373-378`, which already has a `depth` field), and
dump `{guest_address, owner, depth}` for every entry whose `depth` is non-zero at the moment
the guest stops — **one `CsNote` in the existing heartbeat**, no new probe, no new counter.
That names the held address directly instead of inferring it from a counter difference.

**Better use of the remaining budget:** the parent's `NtWaitForSingleObjectEx` retry-loop
finding is a positive, located cause with named threads and a never-signalled event
(`0x833165A0`). The CS probe has produced **three** independent negatives
(`blocked=0`, `leave_unheld=0`, no `BLOCKED`/`TRY-FAIL`/`LEAVE-UNHELD` in 369 files). The
evidence points away from the critical section.

**One genuinely open anomaly worth one cheap check**, not a CS investigation:
`g_cs_enter` is incremented only in `RtlEnterCriticalSection_entry:594` and **not** in
`RtlTryEnterCriticalSection_entry:598-621` (verified: 0 references). So the `CS SAMPLE`
`enter=` field under-counts acquires by the number of successful TryEnters (1 here). With
`kCsSampleStride = 4096` this can shift a sample by at most 1 and changes nothing here — but
any future ratio built on `g_cs_enter` must add `g_cs_try_acquired` or it will be
systematically short.

---

## 8. Status per claim

| Claim | Status | Basis |
|---|---|---|
| `owner=00000000` on every SAMPLE is correct/expected | **CONFIRMED** | `xboxkrnl_rtl.cpp:566,575,587,591` — note only reachable when owner==0 |
| No thread ever blocked on a critical section | **CONFIRMED** | `g_cs_blocked==0` on all 18 samples; `:568` increments on every contended enter |
| No unmatched release (`NOT HELD` at 0 hits) | **CONFIRMED** | `:634-641`; 0 hits in all 369 run files, positive control = 18 SAMPLE lines read |
| `diff=1` is a stable invariant of the run | **FALSIFIED** | 86 snapshots, values `{-2,0,1,2,3}`, 9 zeros |
| `E-L` measures "sections held right now" | **FALSIFIED** | `fh1_switch_main_extdata.cpp:1701-1706` non-atomic loop, Enter read before Leave |
| Negative diffs prove L>E is possible | **CONFIRMED** | `diff=-2` @ log:2455 (newest), `-5` @ (older) |
| Counters frozen at 36674/36673 | **CONFIRMED** | identical across 70 consecutive snapshots from log:4865 |
| Successful TryEnter explains the `__imp__` diff | **FALSIFIED** | `__imp__RtlTryEnterCriticalSection` is a separate counter, `TOTAL 1` |
| A leaked section is the freeze cause | **FALSIFIED** | zero contention measured; a deadlock needs a waiter |
| A section may still be held by a spinning thread | **INFERRED** | consistent with all evidence; not directly observed |
| The two runs are independent corroboration | **FALSIFIED** | critsec logs byte-identical; 64/64 symbols identical |
| Exact identity of any held section | **UNKNOWN** | not observable from any existing probe |

---

## 9. Method notes / positive controls

- All parsing in Python 3. Per the project's hard-won rule, no PowerShell `$matches` used.
- One self-inflicted error worth recording: an inline `python -c` with `\$` inside a PowerShell
  string produced a silently wrong regex and a **false 0-hit** on `fh1_imports.log`. Caught by
  demanding a positive control. This is the exact failure mode the project warns about — the
  first result was "0 matches", which was wrong, and only the raw-line dump exposed it.
- `glob`/`rg` **missed the real source file**. `glob **/xboxkrnl_rtl.cpp` returned only
  `E:\AI\FH1_SWITCH\.local\rexglue-sdk\...\xboxkrnl_rtl.cpp` (25,644 bytes, 2026/9/15) — a
  **stale decoy**. The authoritative file is
  `E:\AI\FH1_SWITCH\.local\pinyon-shift\.local\rexglue\src\kernel\xboxkrnl\xboxkrnl_rtl.cpp`
  (36,247 bytes, 839 lines, 2026/10/5) — under a dot-directory, which ripgrep skips by
  default. A whole-tree Python `os.walk` also **skipped it**, so neither tool alone was
  sufficient; the path was recovered from `ladder-facade/build-facades.sh`.
  **The parent's `xboxkrnl_rtl.cpp:557` and `:635` citations are correct against the real
  file** — `:557` is the `RtlEnterCriticalSection_entry` signature (which contains **no**
  unconditional trace: only `BLOCKED` at `:573` and sampled `SAMPLE` at `:587`), and `:635`
  is the `REXSYS_WARN("RtlLeaveCriticalSection: NOT HELD ...")`.
- `find-critsec-users.py` was launched against the newest tree (233 recomp TUs confirmed
  present). Its **positive control passed with 1,297 hits** and it then **failed/killed on the
  first target** (exit `-1`) — see §4.2. **No target result from it is used in this report**,
  and nothing here depends on it.
