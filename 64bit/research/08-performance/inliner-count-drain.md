# The LTO inliner's count drain in std, and forcing the drained accessors inline (ticket 5897)

Ticket 5897 (p4, impl-5897 on account B to the oldpc job; judged by its account-A implementer, 2026-12-21): option (C) of
`multithreaded-ai-port.md` 13.11. It is a speed experiment on std, separate from the MT AI layer's key-off cost. No change ships
from it. **Result (section 4.2):** forced inline +0.09 % (95 % -0.19 to +0.37), no gain; the cold-callee relink +0.30 %
(+0.16 to +0.44), slower. Evidence and scripts are in `server/evidence/5897/`.
The DLL change is the local fork branch `exp-5897-forceinline` 505dc595cf on `x64-0.1b10f-pins` 90095357a, in the clone
`C:/c5-64bit-work/5897/fork`. It is never pushed; a bundle and a diff are in the evidence folder.

## 1. What std leaves out of line `[C: 5892's remarks relink of std 7f95dc6e and the merged profile 281bbbbd; drain_5897.py, 2026-12-21]`

- **The sites the ticket names are already inlined in std.** getNumDefenders, getYieldWithBuild and IsExpired are visited before
  the drain in std, so their accessor calls get threshold 325 and are inlined (13.11). Only in mt were they out of line.
- **Std's own drained sites are the other sites of the same accessors.** After the path finder's callbacks are visited (line
  283,671 of 304,566), the remaining call sites of the six accessors get threshold 45 and stay out of line. There are 618 such
  sites:

  | Accessor | Out-of-line sites in std |
  |---|---|
  | CvTeam::isAtWar (cost 85) | 251 |
  | CvGlobals::getImprovementInfo (150) | 239 |
  | CvUnitPromotions::HasPromotion (190) | 51 |
  | CvUnit::IsCanDefend (90) | 33 |
  | CvPlayer::CanCrossOcean (150) | 27 |
  | CvGlobals::getRouteInfo (130) | 17 |

  `GetClosestCityDistanceInPlots` has no out-of-line site in std, so it is left out of the experiment.
- **249 of the 618 sites lie in callers that are hot in the profile** (caller's largest block count >= 197,120, the profile's
  hot count; the cold count is 20). Examples: `CvPlayer::setTurnActive` (isAtWar, 6 sites), `FindPathWithCurrentConfiguration`
  (isAtWar 3, IsCanDefend 2), `CvUnit::doTurn`, `canMoveInto`, `CanStackUnitAtPlot` (`drain-std-six.txt`). The caller's count is
  an upper bound for how often a site runs; the site's own count is not in the remarks.
- **The drain covers the whole DLL, not just six accessors.** 414 callees are inlined somewhere at threshold 325 or more and
  refused at 45 elsewhere with a cost below 325. Together they have 33,147 such sites. The largest are getPlayer (14,066 sites),
  getTeam (2,706), isMinorCiv (530) and isMajorCiv (452) (`drain-std.txt`). Overall, std's relink has 106,590 "not inlined"
  remarks at threshold 45 out of 233,707 "not inlined" in total.
- **Why the threshold is 45** `[I: LLVM 19 InlineCost.cpp updateThreshold, from knowledge of the source]`. With a profile, a
  call site gets 45 in either of two cases: the call site itself is cold (`-inline-cold-callsite-threshold`, 45), or the site is
  neither hot nor cold and the callee's entry count is cold (`-inlinecold-threshold`, 45). The second case is the drain: once
  the hottest callers have inlined a callee, its remaining count reads as cold. The remarks print 45 in both cases, so they
  cannot be told apart from the remarks alone.

## 2. always_inline in a PGO build: give the callee a file of its own `[C: pgo_precheck_5897.py, 2026-12-21, clang-cl 19.1.7]`

- **In place, it breaks the callers' profile.** Marking the four accessors `__attribute__((always_inline))` where they are
  defined (CvTeam.cpp, CvUnit.cpp, CvPlayer.cpp, CvPromotionClasses.cpp) gives **32 hash mismatches**
  (`pgo-precheck-inplace.txt`). The reason: the compile-time pre-inliner inlines an always_inline callee into the callers in the
  same file, which changes those callers' CFG, and the profile is matched by a hash of the CFG. The callers that would lose
  their profile include:
  - `CvUnitPromotions::UpdateCache` (261,930,998 counts discarded)
  - `CvTeam::IsAllowsOpenBordersToTeam` (159 M)
  - `canDeclareWar` (79 M)
  - `GetRemainingDisengagementTurns` (42 M)
  - `getAtWarCount` (32 M)
  - `CvUnit::setXY` (15 M)
  - `GetRangeCombatDamage` (8 M)
- **Moved to a new file, it does not.** The definitions were moved unchanged into a new translation unit,
  `CvGameCoreDLL_Expansion2/VP64ForceInline.cpp`, which was added to the CPP list of `build_vp_clang.py`.
  - `#line` directives keep the original file name and line number, so the precondition texts are the same bytes.
  - The old lines are left blank, so the line numbers of the rest of each file do not move.
  - Result: **0 hash mismatches in stock functions** (`pgo-precheck-moved.txt`).
  - One mismatch remains, `CvUnit::IsCanDefend`'s own record (141,812,790 counts). Its callees GetBaseCombatStrength,
    isDelayedDeath and isCargo are defined in CvUnit.cpp, so they were pre-inlined there and cannot be pre-inlined in the new
    file. The forced copies of IsCanDefend therefore carry no branch weights of their own.
- **No caller in CvGlobals.cpp is affected**, so getImprovementInfo and getRouteInfo keep the attribute in place (0 warnings).
- **A pre-check is a short compile, not a build.** It compiles the PCH and the named files with a build's own logged command
  and profile, with another source tree substituted. The baseline tree reproduces the build's objects:
  `CvPromotionClasses.obj` is byte-identical to 5876's rel. Command:
  `python -I server/evidence/5897/pgo_precheck_5897.py C:/c5-64bit-work/5876/rel <tree> <scratch> CvTeam.cpp CvUnit.cpp ...`
  It took about 35 s for 6 files plus the PCH.

## 3. The experiment `[I: plan; results in section 4]`

The arms of `server/evidence/5897/series-rule-5897.txt` (written 2026-12-21 08:27 EST, before any timing):

- **ctl**: std 7f95dc6e.
- **inl**: the six accessors always_inline, built as ctl was (`build.py --unlocked --config release-pgo --shorten --jobs 4`,
  profile 281bbbbd, stubs `keep/pins-5.5/deps-x64-release/stubs`).
- **cold**: 5876's rel objects relinked with `/mllvm:-inlinecold-threshold=325` (`relink_5897.py`). It undoes the drain for the
  whole DLL with no change to the source or the profile, because the compile step is unchanged. lld-link 19.1.7 accepts the
  option (an unknown one fails at once).

How each arm is checked and judged:
- **Preconditions** (`check_5897.py`): inl has every site of the six accessors inlined in its remarks relink and only the one
  expected hash mismatch; cold has fewer threshold-45 refusals than std.
- **Series**: oldpc, quiet, H551-T200, turns 201 to 220, 12 rounds, judged by `judge_5897.py` against 13.9's build-variation
  line of 0.30 %:
  - GAIN: the whole interval below -0.30 %.
  - NO GAIN: the whole interval inside +-0.30 %.
  - LOSS: the whole interval above +0.30 %.
  - Otherwise: MC-B decides.

## 4. Results

### 4.1 The LTO place `[C: 2026-12-21 08:30:55 to 08:48, DESK OVERRIDE #54149, LTO START #54150, END #54151, exit 0; lto_5897.sh]`

Evidence: `server/evidence/5897/lto/` (check.txt, pgo-relf.txt, disasmdiff-std-relf.txt, disasmdiff-std-relc.txt, consoles).

- **inl (build, 321 s)**
  - Build: 62 s compile, 250 s link, link peak private 9,689 MB; repeatability check OK.
  - DLL **34336dc5c9969bf69c9eb8772c1ebaeb6e78ae7c502a7a586a68f6567c9e9456**, 17,281,024 B (std 17,255,936: +25,088 B).
  - PGO: exactly one hash mismatch, IsCanDefend's own record as the pre-check predicted; 0 functions without profile.
  - Narrowing gate OK.
  - Remarks relink (255 s): **every site of the six accessors is inlined** ("always inline attribute"): isAtWar 474,
    getImprovementInfo 408, CanCrossOcean 73, HasPromotion 71, IsCanDefend 53, getRouteInfo 38; 0 not inlined.
    Std counted 618 out of line among these remarks; the counts differ because std reports some sites again after nested
    inlining.
  - std against inl: 598 shared functions differ, 403 in CODE.
- **cold (relink of std's objects, 256 s)**
  - DLL **697c5c9ba1735fe83f5820ad3ca53ea76eda00770887ae36fb3da3161684950f**, 17,329,664 B (+73,728 B).
  - Inlined remarks 71,583 (std 70,859). "Not inlined" at threshold 45: **105,337 against std's 106,590, only 1,253 fewer**.
  - The six accessors barely move: isAtWar 251 to 249 out of line, IsCanDefend 33 to 25, getImprovementInfo 239 to 229.
  - std against cold: 255 shared functions differ, 220 in CODE. Examples: FindPathWithCurrentConfiguration +480 B,
    `CvGame::doTurn` 20,592 to 34,704 B, ProcessDominanceZones +3,056 B, `Serialize<CvPlayer>` and `Serialize<CvCity>` larger.
- **Reading** `[I]`: the large majority of std's threshold-45 refusals are cold call sites, which the cold-callee option does not
  touch. Only about 1,250 are the drain of section 1 (a cold callee at a call site that is not cold). So the drain proper is
  much smaller in std than the 33,147 candidates suggest: most of those sites run rarely in the training.
  inl forces all 618 accessor sites, cold ones included.

### 4.2 The quiet series on oldpc `[L: job 20261221-102823-f381, 2026-12-21 10:30 to 11:14 EST; judged 12:17 by judge_5897.py]`

Setup: oldpc, quiet job alone (foreign load 0.031 cores), headless, save H551-T200, timed turns 201 to 220, 12 rounds, the order
turned by one place each round (`order: OK`). Arms as in section 3: ctl std 7f95dc6e, inl 34336dc5, cold 697c5c9b; server
55b750d0 in every arm; no key, no counters. Grant MC-B TB_GRANT #54152 (GRANT START #54175, END #54186). The job ran the pushed
HEAD 9bae00311 (the grant named beebc03d5; 9bae00311 adds only runbook lines). Evidence: `server/evidence/5897/oldpc-f381/`
(verdict.txt, series.json, windows.tsv, analyze.txt, windowcheck-series.txt, order.txt, cmp-*, profile/).

- **Validity: yes.** 12 good runs in every arm. One ctl run (round 6, 0.172 cores of other processes: svchost, RuntimeBroker) is
  disturbed by the rule and left out, so ctl keeps 11. The statistics of inl and of cold are IDENTICAL to ctl's (15 tables,
  217,613 rows): forcing or relinking changed no game result.
- **Means over the valid runs:** ctl 3.0721 s a turn (n 11), inl 3.0749 s (n 12), cold 3.0814 s (n 12). Coefficient of variation
  over all runs: ctl 0.32 %, inl 0.41 %, cold 0.09 %.

| Against ctl (Welch, 95 %) | Valid runs | All runs (decide nothing) | Rounds slower than ctl | Verdict by series-rule-5897.txt |
|---|---|---|---|---|
| inl (six accessors forced inline) | **+0.09 %** (-0.19 to +0.37) | +0.01 % (-0.30 to +0.33) | 4 of 11 | between: not shown either way; the interval crosses +0.30 % |
| cold (relink, -inlinecold-threshold=325) | **+0.30 %** (+0.16 to +0.44) | +0.23 % (+0.02 to +0.44) | 10 of 11 | between: slower than ctl, not wholly beyond the 0.30 % line |

inl against cold: -0.21 % (-0.47 to +0.05), not shown; decides nothing.

**Reading.**
- **inl: no gain.** The point estimate is +0.09 % and a gain larger than 0.19 % is excluded. By the rule this is "between",
  because the upper bound +0.37 % passes the +0.30 % line; there is no sign of a speed-up. `[L]`
- **cold: slower.** It is slower in 10 of 11 rounds and the whole interval lies above zero. It does not lie wholly beyond the
  0.30 % build-variation line, so by the rule it is not a LOSS. Either way it is not a gain. `[L]`
- **Why there is no gain** `[I]`:
  - The forced sites are mostly cold. Section 4.1 found only about 1,250 sites DLL-wide that are true drain (a cold callee at a
    non-cold site); the other threshold-45 refusals are cold call sites, which run rarely in the training.
  - The accessors are not visible in the time. In the ctl sampled run (51,286 stacks, 2 ms interval), not one stack names any of
    the six accessors, as leaf or as caller (`accessor-self.txt`, from `accessor_self_5897.py` over `folded.txt`). Their
    out-of-line calls therefore cost less than the sampler resolves (well under 0.01 % of a turn). One caveat: lld's identical-code
    folding may list a one-line accessor under a twin's name, which would hide it from a name search. `[I]`
  - So the inlining can save next to nothing. What it does change is code size and layout: inl is +25,088 B, and its
    FindPathWithCurrentConfiguration (20 % of self time) is +1,776 B; cold is +73,728 B, its FindPath +480 B and `CvGame::doTurn`
    20,592 to 34,704 B. Cold's small, steady loss is consistent with that growth in hot code, with no calls of weight removed.
- **The sampled runs (attribution only, one per arm, decide nothing):**
  - The profiler slows the target by about 32 %. ctl-1 is marked FAIL by the job ("host exit 0, last line seen False"), but its
    sampling window (7.97 to 78.93 s, 51,286 walks) matches inl-1's and cold-1's, so its report is used with that note.
  - FindPath moves +1.29 G cycles in inl and +1.17 G in cold (about +2.5 % of its own time). Cold's PathCost moves +1.21 G
    (+6.7 %), although PathCost's code is the same in cold: it is not among the 255 functions that differ in
    `disasmdiff-std-relc.txt`. So single-sample moves of this size are not attributable `[I]`.
  - Entries that drop to 0.00 in `delta-ctl-*.txt` have only left the top-60 list.
- **Outcome for ticket 5897:** no change ships, as planned. Forcing the six drained accessors inline does not speed up std on
  this save. Undoing the cold-callee drain for the whole DLL by the link option makes std slightly slower. Neither is worth
  carrying.
  - Limit: one machine with free cores (oldpc), one huge save, turns 201 to 220.
  - Not tested: the drain's large callees (getPlayer, getTeam: 14,066 and 2,706 sites). They are not accessors of the same kind,
    and section 4.1's split says most of their sites are cold call sites too.
