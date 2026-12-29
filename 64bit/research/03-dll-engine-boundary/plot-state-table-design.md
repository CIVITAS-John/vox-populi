# Plot getters answered in the proxy: the plot table (F1) against a read list (ticket 5606, fork #90, 2026-12-18)

Design and offline proof only, no product code. Marks: `[C]` read in the DLL source at the pin f3ecf56a4 or in this
repository at main 19f3b9f85, `[L]` measured, `[I]` inferred. Numbers of 5572 are in
[ipc-design-and-measurements.md](ipc-design-and-measurements.md) 8.2-8.4, the map answers of 5488 in
[server-host.md](server-host.md) 22.4-22.7. Corrected 2026-12-23 (lead-5605): the columns "after 5605" use slot A's measured
prices (ipc 8.7) in place of the design's guess of 0.9-1.3 us a crossing; the old seconds were 0.73-1.13 us times the calls.


**THE COUNTS AND SECONDS BELOW ARE THOSE OF VP 5.5.1's OWN MAP FILES. With our installer the read list is worth about 0.6-0.75 s a Huge map, not
4 to 6 (2026-12-23, ticket 6027) `[L]`.** Our installer has replaced two Lua files of VP 5.5.1 since 0.1b9 with upstream #13759's (vaderkos; ticket
5575, merged 2026-12-15, installer-notes.md 33): `MapmakerUtilities.lua` and `AssignStartingPlots.lua` score each plot once for natural wonders and
city states. 5606's trace of 2026-12-18 read the release's own files. Proof: the same trace with only these two files exchanged (server's direct mode,
pin 90095357a, seconds a run) gives for all 27 plot getters exactly the counts of 5605's live games on 0.1b9h3, Huge and Small; with the
release's files it gives 5606's table line for line. Map options, sizes, seeds and the map script are the same in all of them.

| map | getter calls, own files | installer's files | answered by the read list | saves today `[I]` | with 5605 on `[I]` | was |
|---|---|---|---|---|---|---|
| Continental_Drift Huge | 4.92 M | 1.42 M | 0.50 M | 0.75 s | 0.54 s | 6.2 s |
| Continents Huge | 4.23 M | 1.17 M | 0.44 M | 0.66 s | 0.48 s | 5.4 s |
| Communitu_79a Huge | 3.91 M | 1.45 M | 0.41 M | 0.61 s | 0.44 s | 4.4 s |
| Continental_Drift Small | 1.34 M | 0.36 M | 0.12 M | 0.18 s | 0.13 s | 1.7 s |

0 wrong answers in each. `CalculateYield` falls from 1,503,690 to 58,566 calls on Huge Continental_Drift, none of them a repeat the list could answer: what the
list was to save, the Lua fix saves already. The old seconds hold only where the two files are not replaced: 5.5.1 with the installer's
box for the Vox Populi files off. VP 5.4.8 and 5.5 get #13759's first six commits from the installer (its table; 5131, 5575) `[C]`; not counted. The 16.5 s of a Huge map script (sections 1
and 7) are from before the fix as well: 5575 measured 18.7 and 20.6 s without it, 8.4 and 8.0 s with it (Continents, 0.1b8h1's dearer
crossing). Tables, tool: perf/evidence/6027/.

## 1. Result

**F1 is not built** (a table in shared memory that a hook in the DLL's plot setters keeps current). The proxy alone does
better: it keeps a plot getter's answer until any call runs that is not on a short read list, the rule 5488 already uses
for the map's structure, and only while a map is generated. No DLL change, no pin batch, no wire change.

| a Huge Continental_Drift map (140 x 88, 12 civs) | calls answered | saved today | saved after 5605 (corrected) | size |
|---|---|---|---|---|
| F1, the DLL's table: every read of a plot's own state | 3.35 M | 4.8-5.3 s | 3.6 s | 40 h and a pin batch |
| **the read list (way L of section 3): own state and `CalculateYield`** | **3.97 M** | **5.6-6.3 s** | **4.2 s** | **8 h** |

`[L]` the counts; `[I]` the seconds (counts times the saving per call, section 2). The gain comes once, at the start of a
new game or at Restart Game. In play there is none (section 2). The map script takes 16.5 s on main against 7.4 s in stock
`[L, 22.7]`, so about two thirds of that gap would go.

## 2. Which getters, what they cost, what they depend on

Cost per call on main `[L, 5572's sampler, arm F]`: a crossing 1.59-1.75 us, an answer given in the proxy 0.17 us
(`Plot.GetX`), so 1.42-1.58 us saved per answered call. With 5605's lean crossing on, a crossing costs 1.26-1.28 us and
`Plot.GetX` 0.20 us `[L, slot A of 2026-12-23, a Small game in play, not in the script]`, so about 1.07 us (was: 0.9-1.3 us expected, 0.73-1.13 us).

Per Huge map, from 5488's profile F1 (5 maps, mean; `server/evidence/5606/gains5606.py`) `[L]` counts, `[I]` seconds:

| class | getters (M calls a map) | calls | upper bound today |
|---|---|---|---|
| S1: one stored field of the plot | GetTerrainType 0.76, GetPlotType 0.61, GetFeatureType 0.48, GetResourceType without a team 0.30, IsWater 0.19, GetArea 0.07, GetLandmass, IsRiver, IsMountain, IsHills, GetImprovementType, IsStartingPlot, IsNaturalWonder | 2.53 M | 3.6-4.0 s |
| S2: a flag the DLL computes and stores in the plot | IsImpassable without a team 0.35, IsLake 0.31, IsFreshWater 0.31, IsAdjacentToLand 0.01 | 0.99 M | 1.4-1.6 s |
| S3: computed at the call from several plots | CanHaveFeature, IsCoastalLand, IsAdjacentToShallowWater, CanHaveImprovement | 0.07 M | 0.1 s |
| S4: plot, owning city, its religion, player, with the display flag the active team | CalculateYield | 1.64 M | 2.3-2.6 s |
| setters, `Map.Rand`, areas, the rest | | 0.25 M | - |

With an argument the class changes `[C]`: `GetResourceType(team)` reads the team's technology and the debug mode,
`IsImpassable(team)` a per-team array; visibility, revealed state, owner, units and cities change in play all the time.

**The interface gains nothing** `[L, counts of epic 2800]`: in 10 Huge AI turns with the checklist's interface steps
(R1-H-luaverify2) the S1 and S2 getters are 32,424 of 7,840,430 Lua calls (0.41 %), about 3,200 a turn, 5 ms a turn. In
the Tiny interface play (F1-T-off) they are 158 of 27,533. What the interface asks of plots is cities, units and
visibility. A count per hover does not exist in our logs; the totals above bound it.

## 3. The four ways, measured on the same calls

**Method** `[L, 2026-12-18 19:07-19:13 EST, SLOTs #48798 and #48822]`. `server/evidence/5606/trace5606.lua` is a map script
that runs another one under counting wrappers, in the server's direct mode (no EXE), with the release DLL of the pin
f3ecf56a4 on VP 5.5.1's data, map and sync seeds 5471. At every getter call the DLL is asked, and each way's kept answer is
compared with the DLL's. The calls are the live game's: on Huge Continental_Drift the trace counts CalculateYield
1,503,690, GetTerrainType 713,053, GetPlotType 605,120 and GetFeatureType 448,698, exactly 5572's live launch D7.

- **A**: an answer is kept per (plot, getter, arguments) and all are dropped when any changing function runs.
- **L**: as A, but everything outside a fixed list drops: the list is the 24 answered getters themselves
  (section 5), 5488's ten map functions and `Map.Rand`.
- **B**: as A, but a plot setter without its recalculate flag drops only its own plot's raw answers.
- **C**: as B, and one miss fetches all of a plot's getters in one crossing (needs a server change).
- **never dropped**: the failing-first arm.

| map | own-state calls / CalculateYield | A | L | B | C | wrong answers A, L, B | wrong when never dropped |
|---|---|---|---|---|---|---|---|
| Continental_Drift Huge, 140 x 88 | 3,347,618 / 1,503,690 | 79.8 / 95.0 % | 75.8 / 95.0 % | 84.4 / 95.0 % | 93.2 % / - | 0 | 10,588 |
| Continents Huge, 128 x 80 | 2,840,973 / 1,324,536 | 80.5 / 93.9 % | 76.4 / 93.9 % | 85.3 / 93.9 % | 93.2 % / - | 0 | 7,066 |
| Communitu_79a Huge, 97 x 66 | 2,814,507 / 1,071,588 | 68.6 / 93.8 % | 64.3 / 93.8 % | 85.4 / 93.8 % | 94.2 % / - | 0 | 6,301 |
| Continental_Drift Standard, 88 x 58 | 1,460,867 / 675,144 | 79.7 / 93.5 % | 75.8 / 93.5 % | 84.2 / 93.5 % | 93.4 % / - | 0 | 4,690 |
| Continental_Drift Small, 72 x 46 | 910,067 / 414,822 | 79.0 / 93.1 % | 74.4 / 93.1 % | 83.5 / 93.1 % | 93.2 % / - | 0 | 3,130 |

Seconds a map `[I]`, today / after 5605 at 1.07 us a call (`hits.txt` has every way, still at the old 0.73-1.13 us):

| map | F1 | L | B |
|---|---|---|---|
| Continental_Drift Huge | 4.8-5.3 / 3.6 | **5.6-6.3 / 4.2** | 6.0-6.7 / 4.6 |
| Continents Huge | 4.0-4.5 / 3.1 | **4.8-5.4 / 3.7** | 5.2-5.8 / 3.9 |
| Communitu_79a Huge | 4.0-4.4 / 3.0 | **4.0-4.4 / 3.0** | 4.8-5.4 / 3.7 |
| Continental_Drift Standard | 2.1-2.3 / 1.6 | **2.5-2.7 / 1.9** | 2.6-2.9 / 2.0 |
| Continental_Drift Small | 1.3-1.4 / 1.0 | **1.5-1.7 / 1.1** | 1.6-1.8 / 1.2 |

Why so few drops cost so little `[L]`: the script changes the map in short passes (29,730 changing calls on Huge
Continental_Drift) and reads it in long ones (start plots, resources). L is chosen over A because its list names only
functions that are answered themselves, plus `Map.Rand`; over B because B's extra 0.2-0.6 s needs a rule per setter that
would have to be proven again at every pin. The trace has no limit on kept answers; a real table has one (section 5).

## 4. F1: what it was, and when it would be worth it again

- **What it was**: a shared section with 16 bytes a plot (terrain, plot type, feature, resource and its number, improvement,
  route, owner, area, landmass, flags for the S2 values and rivers), 0.26 MB on 180 x 94, written by the server's DLL at each
  assignment and read by the proxy instead of a crossing.
- **Why not**: it cannot hold CalculateYield, 31 % of the reads a map script makes; the interface does not read plot state;
  it needs a DLL change, a pin batch and its replay at each upstream release (D429); and a missed writer gives a wrong
  answer, while a function missing on the read list costs one crossing.
- **It would be worth it again if** something in play reads a plot's own state often, above about 100,000 calls a turn or in
  a frame's budget (today 3,200 a Huge turn). Count first: `proxy-lua-calls.tsv`, the S1 and S2 names.

**The writers, as far as read** `[C, server/evidence/5606/writers5606.py and its output writers-f3ecf56a4.txt]`. The fields are
`protected` in CvPlot.h, so the compiler already allows writes only in CvPlot and its two friends CvMap and CvGameTextMgr,
and neither friend assigns any of them. Per S1 field there are three writers: `CvPlot::reset`, one setter,
`CvPlot::Serialize` (a load). Exceptions: `m_eFeatureType` has a fourth, the sync archive, which in a network game takes the
sender's value (CvSerialize.h `loadDelta`); a river flag's setter also writes the flow direction, and
`changeRiverCrossingCount` the count behind IsRiver; `m_bIsImpassable` is written in `updateImpassable`. A map resize or a
new map deletes the plot array and makes a new one (CvMap::InitPlots). A pointer cast of a plot or a memcpy into
the plot array was searched for by pattern and not found; a scratch build that would prove it was not made, since F1 is off.

**The trap in S2** `[C]`: IsLake, IsFreshWater and IsAdjacentToLand return flags stored by `CvPlot::updateWaterFlags`, a
`const` function that "reading" functions call too: `Map.FindWater` with fresh water (CvMap.cpp:1883) and
`Plot.CanHaveImprovement` on shallow water (CvPlot.cpp:2544) rewrite them. The stored flag can be older than the map, and
stock answers the old flag. So neither function may ever be put on a read list.

**Threads** `[C]`: the pin starts no thread that touches plots (CvGlobals.cpp's window watch is the only one). The ported
multithreaded AI (epic 5628) lets workers read snapshots, applies results on the game thread and joins inside the same call
(`research/08-performance/multithreaded-ai-port.md` 2), so no plot changes after a call has returned.

**The rest of the design, for the record** `[I]`: the safest hook is not a call in each setter but the field's type (a class
whose assignment writes the field and the table), so a new writer cannot be missed. A Lua call that writes and then reads
sees its own write, because the DLL stores into the section before it sends the reply and the reply is what the proxy waits
for. The header holds the plot array's address, stride, count and a generation: a pointer outside it crosses; a load, a new
map and a new server process zero the count first. Nothing in it depends on the active player, so a hot-seat change needs
nothing.

## 5. The read list in the proxy: the design

- **Where**: `proxy/src/proxy_mapanswer.h` gets a fourth kind beside 5488's three; `LuaCallImpl` is unchanged otherwise.
- **What is answered**: 23 getters with exactly one argument, a plot instance: the 17 of S1 and S2, IsWOfRiver, IsNWOfRiver,
  IsNEOfRiver and the three river flow directions; and `Plot.CalculateYield` with a yield 0-63 and no, a nil or a boolean
  display flag. (The trace's list also names GetNumResource, GetOwner, GetRouteType and IsFlatlands; no script called them.) Only a status-0 reply with one boolean or one integer is kept.
  Everything else crosses, so **every error text stays the DLL's own**: no argument, nil, a wrong type, a plot
  that is gone, a team argument.
- **When an answer is dropped**: whenever 5488's generation moves (an engine call sent or returned, a call out of the DLL,
  another thread's engine call in flight), and at the send and the return of every Lua call, from any thread, of a function
  that is not on the list. A server-side closure (a Fractal's GetHeight, 57,296 a map) has no name in the proxy and drops;
  that is in L's numbers.
- **When it is on**: only while the asking thread's own engine call is in flight, that is while the map script runs inside
  the game's Init. In play nothing is answered, so no mod's or interface's read in a game can be affected.
- **Why it is exact**: DLL code runs only while the EXE waits in a call into the server `[C, 5488]`. Between two calls on
  the list nothing can have changed a plot, if the listed functions change nothing.
- **Mods**: the game loads the pinned DLL only, so no mod brings another one. A mod that replaces a getter in Lua never
  reaches the proxy's function, or calls it and gets the DLL's answer, as in stock. A map script's own hooks on terraforming
  events run inside a call out of the DLL, which drops the answers.
- **Memory**: its own table (5488's 16,384 slots would be overrun by 12,320 plots times some 20 keys): per plot token a
  generation, a mask and 40 small values, about 100 bytes, 1.6 MB for 16,384 plots, freed when the Init call returns.
- **The list is data, checked at each pin change**: each listed function is a `pure` row of
  `proxy/model/lua-pure-bindings.tsv` with its source lines. `derive_purity.py` already drops a row when the cited code or
  a function it calls changed, and the proxy reads the derived `purity.tsv`: a dropped row makes that function cross and drop
  the answers, which is slower and right. `Map.Rand` changes only the map's random numbers `[C, CvGame::getMapRandNum]` and
  gets a verdict of its own, never `pure`. Today 2 of the 24 answered functions have a row (CalculateYield, IsHills);
  the other 22 are one-line reads of a field or a stored flag, to be audited in the ticket.

## 6. Failing first, and the check for a new pin

1. **On the DLL alone, no build, about 2 min, headless** `[L]`:
   `sh server/evidence/5606/run_trace.sh <bin> <work>`, then
   `python -I server/evidence/5606/hits5606.py <work>/*.tsv`. The bin folder holds VP64Server.exe, its libraries and the new
   DLL. Exit 0 and `CHECK: PASS` need 0 wrong kept answers on all five maps and failing-first counts above 0. Offline test
   of the tool: `mock_trace.py`.
2. **Through the proxy, no game**: `proxy/tools/run_proxy_game.py` generates a map with the 32-bit proxy and the server
   (an earlier verify run of it on a small map made 1.46 M calls of the map script `[L]`). With `local_verify=1` every answer is asked
   again; 0 mismatches and a count above 0 pass. A second arm puts `Plot.SetTerrainType` on the list by a test key and must
   report mismatches.
3. **What one missed changer looks like** `[L]`, wrong answers when only that function is wrongly on the list, Huge
   Continental_Drift / Continents / Communitu_79a: SetTerrainType 834 / 825 / 1,369, SetFeatureType 1,103 / 1,750 / 111,
   SetResourceType 73 / 88 / 104, SetImprovementType 44 / 44 / 49, SetPlotType 0 / 39 / 56.
   **Blind spots**: the three river setters, RecalculateAreas, SetStartingPlot and DefaultContinentStamper give 0 on every
   map: what they change is not read again before another change. A verify run would not see them on the list; the source
   check of section 5 has to.

## 7. Against the other ideas

| idea | gain on a Huge map | in play | size | verdict |
|---|---|---|---|---|
| the read list (this design) | 5.6-6.3 s; after 5605 4.2 s; WITH our installer's Lua files 0.6-0.75 s, after 5605 0.4-0.55 s | nothing | 8 h | was: do it; since 2026-12-23 not worth it (6027) |
| 5605, the lean crossing | alone about 2.4 s of the reads counted above (0.424 us a call, `CalculateYield` 0.657); about 0.8 s at the live game's 1.85 M calls (the count with #13759's files, see the top); measured on a Small map 0.28 s [0.13, 0.44] `[L]`, on Huge not measured | every interface call: about 0.3-0.6 s a turn in a late Huge game | built, measured (slot A, ipc 8.7) | goes on for the interface, not for maps |
| F1 | 4.8-5.3 s | nothing | 40 h, pin batch | no |
| way C, a plot's whole record per crossing | 6.4-7.2 s | nothing | about 16 h, server and proxy | no: 0.8 s more for twice the work |
| 5607, the map script in the server's Lua | with the read list and 5605 done about 4.5-6 s more: the server's own Lua made this Huge map in 4.42 s, below stock's 7.4 s (`[L, n = 1]`, another machine and seed; server/evidence/5607/PLAN.md section 6; corrects "at most about 3 s more") | nothing | 80 h, high risk | its case is weaker now |
| nothing | 0 | - | 0 | Huge maps stay 2.2 times stock's script time |

`[I]` for every second in this table. **Is it worth 8 h once 5605 is in?** Since 2026-12-23 no (the note at the top). Was: yes, at low priority: about 4 s of each new
Huge game and each Restart Game, 1.3-2 s on Standard, with no risk in play. It does not have to wait for 5605 in substance;
both edit `LuaCallImpl` and `proxy_mapanswer.h`, so it is built after 5605's merge to avoid a conflict. (5605 is built and measured; the
clause that this one goes first if 5605 stays paused fell on 2026-12-23.)

## 8. Not proven

- No product code exists. The seconds are counts times 5572's cost per call; no map was timed with the change.
- Only VP 5.5.1, three map scripts, one seed pair, default options. Another script can change and read in a finer mix and
  gain less; it cannot get a wrong answer from that.
- The trace ran in the server's Lua, where `pairs()` can have another order than in the 32-bit game; the four counts
  compared with the live game are equal.
- The cost of an answer is `Plot.GetX`'s 0.17 us; a table of its own may cost a little more or less.
- 22 of the 24 getters have no audited row yet; the trace found 0 wrong answers, which is not an audit.

## 9. The ticket text

One ticket, no split: the part with the gain is the whole of it.

- **Title**: The proxy keeps plot getters' answers while a map script runs (5606's read list): 24 getters, dropped by every call
  not on the list; 4.8-6.3 s less on two Huge maps today, 3.7-4.2 s after 5605; nothing in play
- **Size** 8 h: audit 22 getters and `Map.Rand` 2 h, code 3 h, offline tests and the two headless arms 3 h. Priority 3-4.
  `depends_on`: 5605 (same two files). `requires`: a proxy build. No DLL or pin change.
- **Touches**: `proxy/src/proxy_mapanswer.h`, `proxy/src/proxy_lua.cpp`, `proxy/tests/mapanswer/`,
  `proxy/model/lua-pure-bindings.tsv`, `proxy/model/purity-baseline.json`, `server/evidence/<id>/`, this file, server-host.md 22,
  and the pin-change checklist (one line: section 6's command).
- **Acceptance**:
  1. Offline (`proxy/tests/mapanswer/`): every answered getter, nil, a wrong type, no argument, two arguments and a dead plot
     give the same values or the same error text as a crossing; an unlisted call, a closure, an engine call and a call out each
     drop the answers.
  2. Headless through the proxy with `local_verify=1`, Huge Continental_Drift and Communitu_79a: 0 mismatches and more than
     2 M answers each; with `Plot.SetTerrainType` put on the list by a test key: mismatches above 0.
  3. A row dropped from `purity.tsv` makes that function cross and drop the answers (a test).
  4. The same seeds give the same map with the option on and off, plot by plot (runbook 3.5e).
  5. Map script time on Huge Continental_Drift, 5 launches each way, with statistics (PERFORMANCE.md). Stop point: under 2 s
     saved, it is not merged.
  6. Section 6's command is in the checks of a pin change, with a line on what to do when it fails: take the function off the
     list.
