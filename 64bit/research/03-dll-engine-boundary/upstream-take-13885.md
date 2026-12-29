# Upstream #13885: the empty priority-queue read in CvPlayerAI::GetTopCitadelPlotsCached (ticket 5631, 2026-12-16)

Upstream VoxPopuliTeam/Vox-Populi #13885 (CIVITAS-John, trusted list D358), "Avoid reading an empty queue when choosing
Citadel plots": one commit `ef88829fdf05b0cdd8ad59855c10ca6cce68a288` on upstream `1301e9ec5`, `CvPlayerAI.cpp` +1 -1,
`git patch-id --stable` `54e4d403`. **Open when taken** (2026-12-16 02:4x EST, head unchanged since 2026-12-16 04:48 UTC).
Evidence and scripts: `server/evidence/5631/` (README there). This file is its own until 5620 merges; the MC then moves
it into [upstream-dll-takes.md](upstream-dll-takes.md) as a section.

## 1. Result

- **The empty read cannot crash in any VP64 build, and the take cannot change a game on any build** [C, source and
  headers; L, stand-in]. So: no row in `known-crash-causes.md` and no take on the 5.4.8 hotfix line (the ticket's rule:
  only if the line has the loop AND it can crash). The take is kept as hygiene (the read is undefined behaviour and stops
  a checked STL) and rides the next pin batch: a beta 9 re-cut under D421, otherwise beta 10's batch.
- Branches (new, VP64; nothing on master, pin branches or upstream): `take/upstream-13885-x64-551` `ef985271d` on
  `x64-0.1b9d-pins` `cd49e5a20`, `take/upstream-13885-i0-551` `c31bda0eb` on `i0-0.1b9d-pins` `9c47a68cc`.
- D24 is not run here (MC #44665, 2026-12-16): the pin batch that takes this commit runs D24 on it, as 5563 did.

## 2. The loop, read [C: `git show` of each pin, `pick.log`]

```
for (int i = 0; i < MAX_CANDIDATES && !goodPlots.empty(); i++)    // MAX_CANDIDATES = 5
{
    SPlotWithScore candidate = goodPlots.top();
    m_vCurrentCitadelTargets.push_back(candidate.pPlot);
    goodPlots.pop();
    if (goodPlots.top().score < candidate.score * 0.7f)          // the take: goodPlots.empty() || ...
        break;
}
```

`goodPlots` is `priority_queue<SPlotWithScore>` (default container `std::vector`), returned by value from
`GetBestCultureBombPlots(eGeneral, {}, false)`. `top()` is `c.front()`. The queue runs empty inside the loop whenever the
last candidate is taken without a 30 % drop before it: one candidate, or 2-5 candidates each within 70 % of the one
before (the stand-in's scenarios 1-4, 6 and 10). That is common, not rare.

The function is text-identical (27 lines, same hash) at upstream's base, both 0.1b9d pins, both 0.1b10a pins (x64
`1ce8dcba5`, i0 `99c9aad42`) and the 5.4.8 hotfix line (x64 `d8c97f749`, i0 `26c251e5d`; line 3434 there, 3763 on 5.5.1).
The commit applies cleanly on all six (`git merge-tree`, `pick.log`). It replaces one line, so no `#line` below it moves
(x64 `CvPlayerAI.cpp` has two `#line`, at 3823 and 3874, both after it; i0 none).

## 3. Why the read cannot crash in our builds [C]

What `front()` of an empty vector does depends only on the STL's checking level:

| Build | STL | Checking in the DLL's compile | `front()` on empty |
|---|---|---|---|
| x64 DLL (all configs: fast, release, release-pgo, pgo-instr, debug) | MSVC 14.43 (clang-cl 19.1.7) | `/MD` in every config (`tools/x64-dll/build.py` 766), never `_DEBUG`, so `_ITERATOR_DEBUG_LEVEL` 0 and `_CONTAINER_DEBUG_LEVEL` 0 (`yvals.h` 160-166); the PCH also sets `_SECURE_SCL` 0 | `return *_My_data._Myfirst;` (`vector` 1950-1957): a plain load, no check |
| i0 DLL (release and debug) | Visual Studio 2008 (VC9) headers, clang-cl `-m32` (`build_vp_clang.py`, `vsvars32.bat`) | `CvGameCoreDLLPCH.h` 110-121 defines `_SECURE_SCL` 0 and `_HAS_ITERATOR_DEBUGGING` 0 before `<vector>` (line 134); nothing included before it (`assert.h`, `intrin.h` and theirs) includes `yvals.h`, which would default `_SECURE_SCL` to 1 | `*begin()`; the iterator's `operator*` checks nothing with both off (`vector` 90-106): a plain load |

The load cannot fault: the read happens only right after `pop()` took the last element, so the vector has had at least
one element and its buffer (capacity >= 1) is still allocated; `pop()` is `pop_heap` (nothing for one element) then
`pop_back`, which ends a trivially destructible element without touching its bytes. So `top()` returns **the candidate
just taken**, and the test `candidate.score < candidate.score * 0.7f` is false for a score >= 0 (the loop goes on and
ends at `!goodPlots.empty()`) and true for a negative score (break). Either way the loop ends with the same list as the
take gives. The buffer is not freed memory (the 2026-11-19 note in `speedup-p3-tactical.md` 1 item 4 said "freed or
unused"; corrected there).

Where it WOULD stop: an STL with checked containers. The PCH's own comment and define exist for this; a build without
that define (VC9's default `_SECURE_SCL` 1) or with `_ITERATOR_DEBUG_LEVEL` >= 1 calls the invalid-parameter handler,
which ends the process. No VP64 build is such a build, nor is upstream's (the same PCH and `build_vp_clang.py`).

**Stand-in [L, 2026-12-16 02:4x EST, workstation, `quietlock.py run --light` under `testrun.py`, `test_citadel_5631.py`,
`standin.log`].** The loop is cut verbatim from the fork at `cd49e5a20` (pin) and `ef985271d` (take) into a host with
same-shape shims (`SPlotWithScore`, the queue returned by value), 11 score scenarios, each in its own process, five builds.
73 steps ok, 0 FAIL:

| Build | Pin | Take |
|---|---|---|
| `x64`: MSVC 14.43, `/O2 /MD`, the PCH settings (the x64 DLL's form) | same targets as the take in all 11 | |
| `x86`: clang-cl `-m32` with VC9 headers, `/Ox /MD`, the PCH settings (the i0 DLL's form) | same targets as the take in all 11 | |
| `x64chk`: `_ITERATOR_DEBUG_LEVEL=1` (not a VP64 build) | STOPPED in 6 of 11 (scenarios 1-4, 6, 10) | clean in all 11 |
| `x64asan`: `/fsanitize=address` (vector annotations) | container-overflow in the same 6 | clean in all 11 |
| `x86scl`: VC9 without the PCH's `_SECURE_SCL 0` | STOPPED in the same 6 | clean in all 11 |

So the read is real and past the vector's size (ASan), would stop a checked STL, and in both of our build forms gives the
same result as the take.

## 4. Why the take cannot change a game [C]

- The list is unread for game results on every pin (as `speedup-p3-tactical.md` 1 found on batch 5 and still true at
  `cd49e5a20`, `9c47a68cc` and `d8c97f749`): `m_vCurrentCitadelTargets` is read only by `GetTopCitadelPlotsCached`'s
  return; its only reader `IsNicePlotForCitadel` sets `CvTacticalPlot::bMightWantCitadel`, whose getter
  `isNicePlotForCitadel()` has no caller (the x64 pin's other mention, `CvTacticalAI.cpp` 6187, packs it into a debug
  snapshot of tactical plots, no decision). The member is not serialized.
- On the 5.5.1 x64 DLL the function does not run at all: with `VP64_SPEED_P3` (a marker define of every x64 build since
  5381, `build.py` 700) and `EVENTS_PLOT` = 0 (VP's `NewCustomModOptions.xml` 1054) `IsNicePlotForCitadel` returns false
  without the scan (TA14). Only `VP64_SPEED_P3_VERIFY` builds or a mod set with `EVENTS_PLOT` on call it. The 5.4.8 x64
  line has no P3 and runs the scan, as every i0 DLL does.
- Where the scan runs, section 3 shows the loop's result is unchanged, and the scan's side effects (the closest-city map
  refresh, `PlotCanImprove` with `EVENTS_PLOT`) all happen in `GetBestCultureBombPlots`, before the loop.

So a D24 pair of the take could only repeat the pin's: the MC moved D24 to the pin batch that takes the commit (#44665).

## 5. Branches

**Branches [C, `pick.sh`, `pick.log`, `privacy.sh`, `privacy.log`, `push.sh`, `push.log`].** Own `--shared` clone
`C:/c5-64bit-work/5631/fork` (of 5381's clone, origin set to VP64, handle identity by `fork_identity.py set`).
`git cherry-pick` of `ef88829fd` without `-x`: author John Chen and the author date kept, committer the handle (D329), no
cherry-pick line (D95), upstream's one-line message unchanged; patch id of each pick = upstream's `54e4d403`.

| Branch (new, VP64) | Base | Head |
|---|---|---|
| `take/upstream-13885-x64-551` | `x64-0.1b9d-pins` `cd49e5a203c4021648fe344084e3f0b0740e802e` | `ef985271dc0c29eda07f9170f221505c5ce98970` |
| `take/upstream-13885-i0-551` | `i0-0.1b9d-pins` `9c47a68cc8145ae9b5bca65be964bd2abf5f46d6` | `c31bda0ebffa5711a572def377d73bdf7f82bc41` |

Both pushed to VP64 2026-12-16 02:48 EST after the builds (`push.log`; `fork_identity.py check` and `privacy.sh` clean).

**For the pin batch.** Pick `ef985271d` (x64) and `c31bda0eb` (i0), or upstream's commit once merged; the same commit
applies on 0.1b10a. When a pin moves to an upstream base holding #13885, drop the take. No save field, no `#line`, no
package or `-ia` patch is touched: 5569's `ia-9c47a68cc.patch` (on `w-5569p`; 39 files, `CvPlayerAI.cpp` not among
them) passes `git apply --check` on the i0 take unchanged [C].

## 6. Builds [L, 2026-12-16 02:45-02:48 EST, workstation, plain GAP START #44679 (place 62 of MC hold #44670, beside the SLOT in progress), `gap_build.sh`, `gap.log`]

| Build | Result |
|---|---|
| x64 fast of `ef985271d` (`build.py --unlocked --config fast --shorten --jobs 8`, 5.5 stubs) | exit 0 in 91 s, 0 errors, 0 unresolved, narrowing 796 (baseline 809, **0 new**), DLL `86199ac9...` 13,938,176 B, link repeatable |
| i0 debug of `c31bda0eb` (`build_vp_clang.py --config debug`, `server/evidence/0902/build_x86.sh`) | exit 0 in 70 s, DLL `bcc4d5f5...` 19,920,896 B |

No LTO link (the release-pgo and i0 release DLLs are the pin batch's).

## 7. Not verified

- No game was run with the take: no headless identity and no D24 (MC #44665; section 4 is the argument). No LTO link.
- The stand-in compiles with MSVC `cl` for the x64 forms, not clang-cl; the STL headers, which decide the behaviour, are
  the same.
- A mod set with `EVENTS_PLOT` on was not run (the x64 scan then runs; section 3 covers its loop).
