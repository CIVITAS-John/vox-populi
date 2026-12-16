# The EXE-DLL interface catalogue: method, contents, regeneration

Epic 5300 (the owner's order of 2026-12-02, decision D362; the Architect's proposal
`research/07-architecture-decisions/architect-2026-12-02-interface-catalogue-epic.md`). This file was started by
ticket 5304 (W3, the catalogue), 2026-12-02 02:15-03:28 EST, worker C of team 5300, account B. W4 (5305) adds the
verdicts, the static pass's recall and the tripwire runs; W5 (5306) adds how the page is built and checked.

Marks: `[C]` confirmed by source, model, decompile or counter file; `[L]` verified live; `[I]` inferred. Pin: the DLL
commit of `deps/dll.lock`, `d351d20b3` (Release-5.5-45), the model of 2026-12-01 (`proxy/model/`). Addresses: none in
this file; build 26577625 values never enter it (D363).

## 1. What the catalogue is and where it lives [C]

A structured, regenerable description of everything that passes between the DX11 EXE and the Vox Populi DLL, written
so that a script can build the outside reader's page (W5) without hand-writing. The schema shared by every package of
the epic is `tools/ifcat/schema.md` (version `ifcat-1`: the row key `(interface, method, x86_slot)` with `interface`
= the declaring interface, value conventions, the files of each package, the verdicts A-D and their evidence).

| Path | What |
|---|---|
| `tools/ifcat/catalogue/methods/<interface>.json` | 75 files: the interface record (header and line, chain, implementing wrapper, statements) and one record per own virtual (1,615): key, both slots, signature, the model's policy and rule, marshalling class, `sdk` status, for DLL-to-EXE rows `dll_calls`, `dll_call_sites`, `host_answer` (product path) and `host_answer_direct` (server without an EXE), topics, statements, `purity` (the DLL read path of getters the proxy may answer). `verdict` is empty until W4 |
| `tools/ifcat/catalogue/index.tsv` | the same 1,615 rows flat (for spreadsheets and checks) |
| `tools/ifcat/catalogue/topics/<id>.json` | 31 topic records: boundary, threads, lock, lifetime, order, exports, Lua, database, saves, net, calls by address, SDK headers, what the DLL asks of its host, 11 traps ("what the host must do, what happens if it does not, how it was found") and the Architect's six hypotheses with a status |
| `tools/ifcat/catalogue/order.json` | the order of calls at boot, front end, new game, load, turn, save and shutdown (caller, model key, thread, nested calls) |
| `tools/ifcat/catalogue/curated/*.json` | the hand-compiled statements, attached to interfaces and methods by selectors |
| `tools/ifcat/evidence/5304/` | `engine-calls-all.tsv` (the DLL-to-EXE call audit at the pin) and `sdk-headers.tsv` (the header comparison), `meta.json` |
| `tools/ifcat/catalogue/ifcat_schema.py` | the schema checker every package runs on its tables (key columns, agreement with the model, value sets, no local paths, no build-26577625 column); W0's tables of 2026-12-02 03:06 pass it |

Every statement carries `field`, `text`, `source` (a repository path with a section, the model, committed evidence, or
`dll:<file>:<line>` at the pin), `mark` and `date` (the date of the source's finding). The builder checks that every
cited repository path exists, that every topic's and every order step's method keys are model keys, that the 1,615 keys
are unique, and that no text holds a local path, a tab or a line break.

## 2. The catalogue in words [C unless marked]

- **Three directions.** 63 interfaces with 999 methods the EXE calls (the DLL's 53 `CvDll*` wrappers implement them);
  12 interfaces with 616 methods the DLL calls; and the UI's Lua calling 3,463 DLL Lua registrations, which are in no
  interface header. Slots are equal on x86 and x64 for all 1,615 (proxy-design.md 3).
- **Threads.** The EXE's main thread does boot, front end, new game, load, shutdown, the per-frame slot poll and UI
  Lua; the game-core thread makes one top-level call, `ICvGame1::Update`, and everything the AI, autosaves, hooks and
  net sends do happens nested in it; on large maps render workers read terrain, feature and plot values `[L]`.
  `IsGameCoreThread` is a role (true only inside `Update`), and the DLL picks its pathfinder and caches by it.
  2026-12-12 (ticket 5552) `[C]`: on the stock EXE this holds with the default `EnableGameCoreThreading = 1`; with 0 the
  EXE runs `Update` on its main thread and answers false always (upstream #13847, which adds `CvGame::IsGameCoreUpdate`
  for that). The x64 server answers true only inside the `Update` dispatch whatever the EXE setting, so both checks agree
  there (`upstream-dll-takes.md` 25). The same day #13847 was picked onto both VP 5.5.1 pin lines on VP64 take branches
  (`take/upstream-13847-x64-551`, `-i0-551`; `upstream-dll-takes.md` 25.4); the pins have not moved.
- **The lock.** `CvDllGame` and `CvDllPlayer` take the EXE's recursive game-core lock in their constructors; the DLL's
  `HasGameCoreLock` switches caches on and releases one level around Lua hooks. Nearly all of the ~317 lock calls per
  frame are re-entries; measured waits are negligible `[L]`.
- **Lifetime.** No reference counts: every object is a fresh wrapper released by `Destroy`; `QueryInterface` by GUID.
  The EXE destroys the game context after every use and gets it again from `DllGetGameContext`, which is therefore
  called many times, not once (corrected in `../02-exe-internals/load-sequence.md` 6 by this ticket). DLL objects the
  DLL passes to the EXE are borrowed for the call only, in every handler read `[C]`.
- **Policy as designed and as built.** The model classes the EXE's methods 58 local, 383 mirror, 558 sync and the
  DLL's 39 post, 47 server_local, 224 sync, 306 unused. The runtime generator does not read this column; as built,
  the proxy answers locally only the canonical handles, their `Destroy`, the lock depth, 24 slot-poll getters,
  `HasTurnTimerExpired` with the timer option off and six plot getters, and the server keeps only the lock, the thread
  role, `IsGameCoreExecuting`, the file system and log files and (after its first answer) `GetScriptSystem`. The
  model's `server_local` for the script system and `GetCacheFolderPath` is design, not what runs: both cross.
- **Outside the interfaces.** The DLL's export `DllGetGameContext` (and, in the 64-bit build only,
  `DllGetOutOfProcessInterfaceVersion`); the 22 functions the DLL resolves from the EXE by name, through which it also
  reaches the file system and log files; the `Database::Connection` pointer (no virtuals: the DLL calls the closed
  library directly); the EXE's `FDataStream` objects in 32 save, load and sync methods; the Lua VM (states, the DLL's C
  functions, GameEvents through the script system); net messages (every `send*` comes back as a `Response*` from the
  EXE's net layer, even in single player); and upstream's own table of 69 EXE symbols the DLL reads, writes or calls
  by address after a byte-signature check, never writing code or read-only data.
- **Order of calls.** `order.json` holds boot, front end, new game, load, turn, save and shutdown, each step with its
  thread and nested calls, from traces of the real EXE (`../sources/civ5-headless/engine-contract.md` 3-8), the
  proxy's live runs and the EXE's save-body reader (`server-host.md` 17.1).

## 3. The implicit contract: the traps [C, L as marked in each record]

Each is a topic record with `must`, `if_not` and `found_by`, every part sourced. None of them can be read from the
headers; every one was found by a failure or a trace.

| Topic id | In one line |
|---|---|
| `thread-role` | `IsGameCoreThread` true only inside `Update`, false in new-game work on the main thread |
| `game-core-lock` | a recursive depth per thread; true throughout `Update` and while a game or player wrapper lives |
| `context-destroy` | the EXE destroys the context after each use and keeps using it |
| `borrowed-arguments` | an argument wrapper lives for the whole call, whatever the EXE does with QueryInterface and Destroy inside |
| `saves-streams` | the load body comes through a stream with no size whose reads never come up short |
| `lua-multret` | the EXE's `CallFunction` loses the last result when asked for all results |
| `net-loopback` | every send with a response must come back, after the sending call and before the next `Update` |
| `getters-that-write` | `HasTurnTimerExpired`, `SelectSettler`, `GetGameOption` by name change saved state |
| `pointer-walkers` | the unit-node and selected-city walkers use pointer identity as their protocol |
| `shutdown-order` | `setGameStarted(false)` before any `Uninit`; `GetDone` true |
| `new-game-setup-traps` | clock seeds before pinning, `GetEvaluatedMapScriptPath` must copy, the EXE's own leader choice, the paused first Updates |

## 4. The pin's interface headers against the original SDK (verdict D's second half) [C, 2026-12-02]

**Question.** Is every method the model lists at the pin declared, in the same place and with the same types, in the
header the EXE was compiled against? A method missing there would be verdict D ("cannot be called").

**Method.** The official Civilization V SDK is installed on the workstation from Steam (`Sid Meier's Civilization V
SDK`, folder `CvGameCoreSource`, the DLL source Firaxis published with its headers). It was read in place; nothing of
it is committed (no declaration, diff hunk or line text), and the comparison output names methods only as the pin's
public headers name them. `python -I tools/ifcat/catalogue/sdk_compare.py --sdk <SDK>/CvGameCoreSource --src <DLL
source at the pin> --out tools/ifcat/evidence/5304/sdk-headers.tsv` reads the eight header files the model names
(`CvDllInterfaces.h`, `CvDllInterfaces2.h`, `ICvDLLUtility.h`, `ICvDLLUserInterface.h`, `ICvDLLScriptSystem.h`,
`ICvDLLDatabaseUtility.h`, `FireWorks/FIFile.h`, `FireWorks/FILogFile.h`) in both trees and compares, per interface
class, the own `virtual` declarations in declaration order, with comments, the `DLLCALL` macro, source annotations
(`_Ret_maybenull_`) and parameter names removed. Under single inheritance with no virtual bases two classes with the
same sequence of names and parameter types have the same slots, whatever the compiler's overload ordering.

**Answer.** 1,614 of the 1,615 virtuals are declared identically and in the same order; the SDK's classes declare no
virtual the pin lacks; all 75 classes exist in the SDK. One method differs: **`ICvRandom1::GetSeed` returns a 64-bit
integer at the pin and a 32-bit one in the SDK** (same slot, 7). So **no method is verdict D by the headers**;
verdict D can come only from the EXE never obtaining an interface (W1's GUID inventory). The text diff of the same
files (read in the scratch folder, not kept) agrees: the other differences in these headers are not in any vtable
(`ICvUnknown` loses an `operator delete` that called `Destroy`, and `Destroy` becomes public; an owning pointer class
that calls `Destroy` replaces `auto_ptr`; GUID initialisers gain braces; two methods get "deprecated" comments; the
three pure virtual destructors of the file-system and log classes get their bodies outside the class; two
declarations are joined onto one line).

**`GetSeed` [I].** On x86 a 64-bit integer comes back in EDX:EAX; an EXE compiled against the 32-bit declaration
reads EAX, the low half, so the call is compatible as far as the EXE uses only the low half. Whether the EXE calls it at
all is W4's verdict.

**Not verified.** That the SDK's headers are exactly those the shipped EXE (build 4390913) was compiled against: the
SDK is the last Firaxis published for the expansion and DLLs built from it work with this EXE, which supports but does
not prove it. Not compared: `CvEnums.h` (enumeration values passed across the boundary; 1,311 differing lines, most of
them Vox Populi's added values) and `CvStructs.h` (the structures passed by value or pointer: the text diff shows only
constructor initialiser order, an include guard and helper code after the structures, no member change) `[C for the
diff read, I for "no member change" beyond the lines read]`.

## 5. The DLL-to-EXE side at the pin [C, 2026-12-02]

`python -I server/tools/audit_engine_calls.py --src <DLL source at d351d20b3> --all --out
tools/ifcat/evidence/5304/engine-calls-all.tsv` (3 min 8 s, read only): 443 rows for the five audited families
(`ICvEngineUtility1-4`, `ICvUserInterface1-2`, `FIFileSystem`, `FILogFileMgr`, `FILogFile`; one row per method
name, so overloads share a row's count). Call sites found for 270 (46 answered by hand-written server code, 224 by
generated stubs, in the server's direct mode); 16 methods the model marks as called have no site by this text scan.
The model (`proxy/model/model.json`, `used_by_dll`) counts 310 of 616 called at the pin. Compared with the 9007 audit
(`tools/drift/evidence/9007/engine-calls.tsv`, pin e9d0c4837 of 2026-11-10: 285 rows, 52 server, 233 stub), the
numbers moved with the pin and with the server's hand-written overrides; the catalogue uses the pin's file.

On the product path (`host_answer` in the records): 21 called methods are answered in the server (the four lock
methods, `IsGameCoreThread`, `IsGameCoreExecuting`, and the file system and log methods), 289 cross to the EXE, 306
are never called.

## 6. Contradictions found and what was done [C]

| Where | What | Done |
|---|---|---|
| `../02-exe-internals/load-sequence.md` 6 | "called `DllGetGameContext` once" against `proxy-design.md` 17.4 and 34.1 (the EXE's context getter calls it on every use) and the proxy's code (answers every later call) | corrected at the source, dated, old text traced |
| `proxy-design.md` 17.4 | the pointer at 0x2DD201C marked `[I: DllGetGameContext]`, confirmed `[C]` in 34.1 | a dated note at 17.4 |
| `proxy/model/model.json` against `proxy-design.md` 11.2 and the server's code | the model classes `ICvEngineScriptSystem1`, `ICvEngineScriptSystemArgs1`, `GetScriptSystem` and `GetCacheFolderPath` `server_local`; as built they cross | recorded in the catalogue (`model-policy` topic, method statements); the model is generated and not in this ticket's touches |
| `interfaces-and-traffic.md` 1 and 6 | the boundary's counts of 2026-11-09 (55 interfaces, 1,106 methods, 164 DLL-to-EXE methods used) stand without a pointer to the model's 63/999 and 310 at the pin | sent to lead-5300 as a FINDING (the file is W0's and W2's) |

## 7. Regenerating [C]

```
python -I server/tools/audit_engine_calls.py --src <DLL source at the pin> --all --out tools/ifcat/evidence/5304/engine-calls-all.tsv
python -I tools/ifcat/catalogue/sdk_compare.py --sdk <SDK>/CvGameCoreSource --src <DLL source at the pin> --out tools/ifcat/evidence/5304/sdk-headers.tsv
python -I tools/ifcat/catalogue/build_catalogue.py          # writes methods/ and index.tsv, then checks; exit 1 on any error
python -I tools/ifcat/catalogue/build_catalogue.py --check  # checks that the committed files are what the inputs give
```

After a pin change: regenerate the model (`proxy-design.md` 1a), rerun the two evidence commands, rebuild; a curated
rule that no longer matches anything fails the build, and a topic naming a method the model lost fails the check.

## 8. Not verified

- Section numbers in statement sources are checked by eye only; the builder checks that the cited file exists.
- The statements were compiled from the knowledge base, not re-measured; their marks are the sources' marks.
- Threads and lock state are given per interface family and per traced method, not for each of the 1,615 methods:
  most methods have none of their own (they inherit the family's statement in the page).
- The headers' match with the EXE's own compile (section 4).

## 9. Verdicts, the static pass's recall and the tripwire (ticket 5305, W4) [C unless marked]

Workers D, F and J of team 5300, 2026-12-02 from 05:09 EST (offline pass 05:28; rerun with W2's table 14:20).
**State, final (2026-12-02 18:35): reconciled with W2's final table (5303 at `9d09c28fc`: situations S2 setup
screens, S3 net orders, S4 combat, S5 diplomacy, S1 the two release journeys, S6 strategic view and victory, S7 a
World Builder map, S8 a two-human INTERNET game on a pair of Goldberg copies; 15 own runs on EXE build 26577625, plus
506 runs it harvested from other tickets' local folders), W4's hand reviews and its sweep of the EXE's Lua
registrations (worker J, 17:40-18:02, 9.3), and the tripwire of 18:32 (9.7). Earlier passes are in brackets where
they differ: before S8 (17:56), W2 part 2 (16:2x), part 1 (14:20), offline (05:28).** Pin `d351d20b3`, model of 2026-12-01. Inputs (committed, or with the blob they have on W2's branch; listed
in `tools/ifcat/evidence/5305/meta.json`): W0 `tools/ifcat/evidence/5301/` (stored counters: 66 repository runs and 511
local runs with the EXE as host), W1 `tools/ifcat/evidence/5302/` (static pass over EXE build 4390913), W2
`tools/ifcat/evidence/5303/` (`seen.tsv`, `method-situations.tsv`), W3 `tools/ifcat/catalogue/index.tsv` and
`tools/ifcat/evidence/5304/sdk-headers.tsv`, and W4's own hand review `tools/ifcat/evidence/5305/hand-sites.tsv`.

### 9.1 Method

`python -I tools/ifcat/reconcile/reconcile.py [--w2 tools/ifcat/evidence/5303] [--tripwire <tripwire.tsv>]` writes
`proxy/model/exe-call-verdicts.tsv` (1,615 rows, schema `ifcat-1` section 3 W4, plus the optional columns `live_basis`,
`live_count`, `live_situation_class`, `patch_caller`, `static_how`, `static_weak`, `obtained_by`, `counter_visible`)
and `tools/ifcat/evidence/5305/` (`disagreements.tsv`, `per-interface.tsv`, `recall.tsv`, `meta.json`). Until 5303 is
on `main`, W2's files are taken from its branch into the worktree without committing them (`git archive -o <scratch>/w2.tar
origin/task-5303-ifcat-w2 tools/ifcat/evidence/5303`, `tar -xf`, copy to `tools/ifcat/evidence/5303/`); `meta.json`
then gives their blob ids with the suffix `(uncommitted)`, the ids the same bytes have on W2's branch. Per EXE-to-DLL
method, in this order:

- **A** when a counter file of a run with the EXE as host counted it (W0's repository or local runs, W2's runs) and the
  call is not explained by the patch alone: a method the patch's own proxy code calls (W1 `patch-callers.tsv`, 50
  methods, and W2's `patch_caller` column, 3 methods, all among W1's 50) is A only when the EXE also has a call site of
  it (47 such methods since the sweep, 46 before: A with mark `I`, listed as `patch_also_calls`). `live_basis` names the evidence: `repo` (W0's
  repository runs), `local` (W0's local runs), `w2` (W2's own runs, its `method-situations.tsv`) and `w2h` (only the
  runs W2 harvested from other tickets' local folders: local runs of many proxy builds, weighed like W0's `local`).
  Mark `C` needs `repo` or `w2`; a sighting only in local or harvested runs is `L`, or `I` when the EXE has no site
  either (an older proxy build calling it itself is then not excluded).
- **B** when not A and W1 found a call site, or W4's hand review did (`hand-sites.tsv`, same columns as W1's
  `call-sites.tsv`, `how` = `hand`; 9.3).
- **D** when the EXE never obtains the interface (no pointer source in W1's `pointer-sources.tsv` for it or for any
  interface derived from it) or W3's header comparison says the method is not in the SDK header.
- **C** otherwise.

`rate_class` comes from W2 where W2 saw the method, else from the committed proxy snapshot files
(`vpproxy-snapshot-methods.tsv`, 54 files: the highest calls per frame in any snapshot; only `per_frame` and `busier`
can be told this way). `live_thread` comes from W2 only: no stored counter file names a thread.

### 9.2 Verdicts (final, 2026-12-02 18:35; before S8 (17:56), W2 part 2 (16:2x), part 1 (14:20) and the offline pass (05:28) in brackets)

| Verdict | Methods | Mark |
|---|---|---|
| A called | **708** [703, 702, 689, 656]: 479 seen in W0's repository runs, 661 in W2's own runs (47 not); 51 only in W2's own runs; 16 only in local or harvested runs | `C` 645 (repository or W2's own runs), `L` 16 (local or harvested only), `I` 47 (the patch also calls it; no local-only sighting is left without an EXE site) [`C` 612, `L` 44 before S8; `L` 34, `I` 56 at 16:2x] |
| B call site, not seen live | **137** [142, 135, 145, 176] (20 of them only on sites whose pushed bytes differ from the argument size: weak) | `C`, `I` for the weak |
| C no call site found | **154** [154, 162, 165, 167] | `I` |
| D cannot be called | **0** [0, 0, 0, 0] | |

W2's S8 (18:30, two-human INTERNET game, host and joiner, turns 0-3) `[C]`: 5 B to A, `ICvNetworkSyncronization1::SyncCities`,
`SyncPlayers`, `SyncUnits` (at turn ends, thread `ui`) and `ICvPreGame1::setCivilizationKeyPackageID`,
`setLeaderKeyPackageID` (on the joiner, 24 calls each); none is a patch caller. No C method was seen, so C stays 154.
28 A methods seen before only in local or harvested runs were counted in S8's own runs and go from mark `L` to `C`,
among them all 10 harvest-only `ICvPreGame1` methods of 9.3 (front-end window, thread `ui`).

The Lua-registration sweep (17:56, 9.3) `[C]`: 7 C to B (`ICvPreGame1::autorunTurnLimit`, `leaderKeyAvailable`,
`overrideScenarioHandicap`, `setMultiplayerAIEnabled`, `readActiveSlotCountFromSaveGame`,
`ICvGameDeals1::GetProposedDeal`, `ICvWorldBuilderMapLoader1::GetMapPlayers`: an EXE site found, never seen live) and
1 C to A: `ICvPreGame1::quickMovement`, seen live but called by the patch's pacing glue too, was C for want of an EXE site
(9.4); its EXE site (the Lua function `GetQuickMovement`) makes it A with mark `I` under the rule of 9.1, like the other
46 methods both call. 19 A gained their first site (9.3), among them the 10 harvest-only `ICvPreGame1` methods, mark `I` to `L`. No A went down.

What moved `[C]`: 33 B to A, the `ICvNetMessageHandler1/2/3` responses W2's S3 sent by Lua network orders on a turn-200
save (`ResponseCityBuyPlot`, `ResponseSellBuilding`, `ResponseRenameCity`, `ResponseRenameUnit`,
`ResponseSetCityAIFocus`, `ResponseSetCityAvoidGrowth`, `ResponseGiftUnit`, `ResponseMinorCivGiftGold`,
`ResponseMinorCivGiftTileImprovement`, `ResponseMinorCivBuyout`, `ResponseMinorNoUnitSpawning`,
`ResponseBarbarianRansom`, `ResponseDiploVote`, `ResponseGreatPersonChoice`, `ResponseLiberatePlayer`,
`ResponseReturnCivilian`, `ResponseExtendedGame`, `ResponseEnhanceReligion`, `ResponseMayaBonusChoice`,
`ResponseFaithGreatPersonChoice`, `ResponseFaithPurchase`, `ResponseStageCoup`, `ResponseIgnoreWarning`,
`ResponseArchaeologyChoice`, the four league `Vote`/`Propose` `Enact`/`Repeal`, `ResponseLeagueEditName`,
`ResponseGoodyChoice`, `ResponseSetSwappableGreatWork`, `ResponseSwapGreatWorks`, `ResponseChangeIdeology`), each seen
once, thread `ui`. Every one has a W1 call site, and none is a patch caller (the proxy forwards them; the patch never
sends one itself), so they are A with mark `C` and raise the recall. 2 C to B: `ICvPlot1::GetBuildTime` and
`GetBuildProgress`, whose EXE site W4's hand review found (9.3). No A went back to B or C.

W2's part 2 (16:2x) `[C]`: 10 B to A (`ICvBuildInfo1::GetImprovement`, `ICvGameContext1::GetNumBuildInfos`,
`ICvPlot1::GetBuildTime`, `GetBuildProgress` in S6's strategic view; `ICvDealAI1::DoEqualizeDealWithHuman`,
`ICvGameDeals1::GetTempDeal`, `SetTempDeal` in a diplomacy discussion; `ICvGameContext1::GetVictoryInfo`,
`ICvTeam1::GetLeaderID`, `ICvVictoryInfo1::GetType` at a victory) and **3 C to A**, methods with no call site found:
`ICvDealAI1::DoHumanDemand` (a demand made, thread `ui`, once) and `ICvGameDeals1::GetHistoricDeal`,
`GetNumHistoricDeals` (the deal lists, thread `core`, per turn). None of the 13 is a patch caller. The 3 C to A are
static-pass misses, since explained and their sites found by W4's second hand look (9.3); reported as tripwire-class finds (a C method seen live).

The A rows now carry W2's `live_thread` (694 of 708; empty for the 14 seen only in W0's runs, which name no thread)
and `rate_class` (all 708: per_event 290, per_turn 270, once 68, busier 52, per_frame 28) and
`live_situation_class` (from W2's labelled windows, else the busiest harvested run's class).

**No method is D** `[C]`. Every one of the 63 EXE-to-DLL interfaces has a pointer source in the EXE (the export, a
method that returns it, a `QueryInterface`, or a parameter of the EXE's own handlers), and the pin's headers declare
every method as the SDK does (section 4). `ICvBuildingInfo1`'s GUID is absent from the image (W1), but the EXE gets the
interface as the return value of `ICvGameContext1::GetBuildingInfo`, and 9 of its 10 methods are A.

Per interface (A/B/C of the methods it declares; all of `per-interface.tsv`; 18:35): `ICvPreGame1` 155/26/24,
`ICvGameContext1` 93/23/23, `ICvGame1` 57/10/12, `ICvPlayer1` 52/4/6, `ICvPlot1` 41/5/8, `ICvUnit1` 36/2/5,
`ICvGameDeals1` 11/3/0, `ICvDealAI1` 4/1/1,
`ICvNetMessageHandler1` 24/11/0, `ICvNetMessageHandler2` 13/2/0, `ICvNetMessageHandler3` 13/1/0,
`ICvWorldBuilderMapLoader1` 3/6/14, `ICvGameAsynch1` 6/0/12, `ICvNetworkSyncronization1` 8/0/1. Interfaces with no A at all: `ICvGameContext3` (its one
own method `Debug_GetHeap` is B, see 9.5), `ICvGameOptionInfo1`, `ICvPlayer3`, `ICvPromotionInfo1` (all B;
`ICvVictoryInfo1` has its first A since part 2).

`ICvRandom1::GetSeed`, the one method whose return type differs from the SDK's (section 4), is **A**: the EXE calls it
(W0 repository runs, one W1 site). Under the SDK's declaration the EXE reads only the low 32 bits of the 64-bit seed the
pin returns `[I: x86 return in EDX:EAX, the EXE compiled against a 32-bit return]`.

### 9.3 Recall of the static pass (`recall.tsv`, final, 2026-12-02 18:35; before S8 (17:56), 17:30 (W2 part 2 and the second hand look) and earlier passes in brackets)

| Live set | Found / seen | |
|---|---|---|
| W0 repository runs, as W1 stated it (W1's sites only) | 464/479 = 96.9 % | typed sites only: 445/479 = 92.9 % |
| W0 repository runs with W4's hand sites, patch-only methods out (none left since `quickMovement` has its EXE site) | 468/479 = 97.7 % [464/478] | |
| the same without every method the patch calls (strict) | 425/436 = 97.5 % [422/436] | |
| W2's own runs alone (15 runs on the product path), patch-only methods out | 649/661 = 98.2 % [616/628, 606/627, 526/543] | strict, every patch-called method out: 605/617 = 98.1 % [572/584, 563/584] |
| every verdict A, W1's sites only | 664/708 = 93.8 % [659/703, 659/702, 651/689, 618/656] | |
| W0 repository and local runs, patch-only methods out | 642/657 = 97.7 % [622/656] | |
| **every verdict A, W1's and W4's hand-review sites** | **693/708 = 97.9 %** [688/703, 668/702 = 95.2 %, 655/689] | strict, every patch-called method out: 646/661 = 97.7 % [641/656, 622/656] |

Patch callers never count as EXE evidence: a method whose only known caller is the patch (the three move-path
`ICvUnit1` checks; `quickMovement` until the sweep found its EXE site) is C whatever the counters say, and a method the
patch and the EXE both call is A only on the EXE's site (mark `I`). The strict rows drop all 47 of those as well; the
recall barely moves (97.9 to 97.7 %), so the patch's calls do not carry it. Part 2's 3 C to A methods (9.2) first lowered it to 665/702; the second hand look
below found their sites (17:30).

**W4's hand review, 2026-12-02 14:05-14:20 `[C: read on a local decompile of build 4390913, nothing of it committed,
D83]`.** One EXE function at 4390913 VA `0x0069aa50` holds W1-untyped vtable calls at exactly the four route getters'
slots with the right pushed bytes (the only function of the EXE that has all four; found from W1's local `calls.tsv`
and `typed-sites.tsv`). Read by hand: the function receives the map in a register, which W1's typing does not follow
(`ICvMap1::GetGridWidth`, `GetGridHeight`, then `GetPlot(x, y)` per plot), and on each plot it asks the river edges,
the plot type, `GetRouteType`, `IsRoutePillaged`, `IsImpassable` and `IsTradeRoute(player)` with the active player
read once at its start (`ICvGame1::GetActivePlayer`, typed), and for each build type with an improvement
(`ICvGameContext1::GetNumBuildInfos`, `GetBuildInfo`, `ICvBuildInfo1::GetImprovement`, typed) `GetBuildProgress(build)`
twice and `GetBuildTime(build, NO_PLAYER)`, whose quotient it stores as a progress fraction in a per-plot record. So it
builds a per-plot record of the whole map: rivers, roads and build progress. The seven sites are in
`tools/ifcat/evidence/5305/hand-sites.tsv` (`how` = `hand`, mark `C`). Effects: the four route getters (A) now have
their EXE site, and `ICvPlot1::GetBuildTime` and `GetBuildProgress`, C before, are **B**.
Configuration nuance `[L]`: the four route getters were counted only in 0844's four comparison runs (leader screens and
strategic view, proxy and server `7b58a8214`: 61,219 calls of each route getter over the four) and, for `IsTradeRoute` and
`IsImpassable` only, one run of 5092 (the worker planner's hex grid, `ce806d321`; 870,284 calls of each over the five), never in W0's repository runs or W2's own 8 runs. W2's reading was that the server now
draws the roads, so the EXE no longer asks `[I]`; the site says more precisely that the EXE asks when this per-plot
record is rebuilt, which the 0844 runs (the strategic view) reached and W2's S2-S4 did not `[I]`. **Confirmed by W2's part
2 (16:2x) `[C]`**: S6 (strategic view on, pans, zooms and a plot click, proxy and server `37be55edc`, the product path at
`main`) counted all four route getters and both build getters, rate `busier`, threads `aux` and `ui`. So the EXE still
asks them today, in the strategic view; W2's part-1 reading that the server's road drawing had made them disappear
does not hold (corrected 2026-12-02 16:2x). Mark `C` now.

**W4's second hand look, 2026-12-02 17:2x-17:30 `[C: read in the bytes of a local copy of build 4390913; nothing of it
committed, D83]`**, for the 3 C to A methods of part 2. The EXE registers its Lua functions by pushing each C function's
address and name; the names `DoDemand`, `LoadHistoricDeal` and `GetNumHistoricDeals` lead to three small Lua functions,
each of which calls one method of an EXE UI object: `0x00640510`, `0x006b64b0` and `0x006c0040`. Each gets the game
from the EXE's game-holder helper (the same helper as in the per-plot record function above), then:
`0x006c0040` asks `ICvGame1::GetGameDeals` and calls `ICvGameDeals1::GetNumHistoricDeals(player)` (site `0x006c007e`);
`0x006b64b0` asks `GetGameDeals`, `GetDeal` of its own deal id and `ICvGameDeals1::GetHistoricDeal(player, index)`
(site `0x006b6507`); `0x00640510` asks `ICvGame1::GetActivePlayer`, the player, `ICvPlayer1::GetDealAI` and calls
`ICvDealAI1::DoHumanDemand(deal)` (site `0x006405b4`). **Why W1 missed them** `[C]`: Ghidra made no function at these
entries. The code is reached only through pointers (the Lua table and the UI object's own virtual table), so the
analysis never created a function at `0x006b64b0` or `0x00640510`, and split `0x006c0040` into two fragments with
wrong entries (`0x006c0050`, `0x006c0070`): W1's `calls.tsv` holds that call with 4 pushed bytes instead of 8 and no
receiver. W1's pass reads per function, so code outside any function or cut off from its start is invisible to it.
The three sites are in `hand-sites.tsv`. (W1's own misses `ICvDealAI1::DoHumanOfferDealToThisAI`,
`ICvGameDeals1::GetCurrentDeal` and `GetNumCurrentDeals`, marked "probably the same case, not read" at 17:30, were read
by the sweep below and are the same case: corrected 17:56.)

**W4's sweep of the EXE's Lua registrations, 2026-12-02 17:40-17:56 (worker J) `[C: read in the bytes of a local copy
of build 4390913 with scratch scripts; nothing of the bytes committed, D83]`.** The EXE registers each Lua function with
the same short sequence: push the C function's address, push the Lua state, push a closure, push the name, store it in
the table. A scan of `.text` for that sequence lists 766 (name, C function) pairs. Two passes over them:

- *Pre-game functions.* 112 of the Lua C functions call the EXE's pre-game helper `0x004455d0` (it asks the global game
  context for `ICvGameContext1::GetPreGame`) and then call the pre-game's vtable directly. Naming each such slot by the
  pin's `ICvPreGame1` table gives a method whose name matches the Lua name in every case read (`IsHotSeatGame` calls
  `isHotSeatGame`, `SetPrivateGame` calls `setPrivateGame`, ...), which confirms the receiver. 14 of the methods so
  called had no site so far. (Slot-3 calls in `CopyLastAutoSaveToSteamCloud` and `GetLoadFileName` would name
  `advancedStartPoints`; their receiver is not shown to be the pre-game, so they are not taken `[I]`.) `GetPitbossTurnTime` asks `QueryInterface` on the pre-game with the `ICvPreGame2`
  GUID (the same 16 bytes as W1's `guids.tsv` row) and calls `ICvPreGame2::pitBossTurnTime` on the result.
- *Name match.* For each C method and each A method without a site, the Lua functions whose name matches it, walked two
  calls deep for a vtable call at the method's slot, then read by hand: the deal functions call EXE UI methods that get
  the game from the game-holder helper, then `ICvGame1::GetGameDeals` (`LoadCurrentDeal` calls
  `GetCurrentDeal(player, index)`, `GetNumCurrentDeals` calls `GetNumCurrentDeals(player)`, `LoadProposedDeal` calls
  `GetProposedDeal(player, player)`, each result copied into the UI deal with `ICvDeal1::CopyFrom`); `DoProposeDeal`
  gets an `ICvPlayer1` for the other party, `ICvPlayer1::GetDealAI`, and calls `DoHumanOfferDealToThisAI(deal)`;
  `GetMapPlayers` asks the context for `GetWorldBuilderMapLoader` and calls `ICvWorldBuilderMapLoader1::GetMapPlayers`.

28 sites (27 methods, 8 of them in the configuration step below) went into `hand-sites.tsv` (mark `C`, note
"Lua-registration sweep"): A methods that gained their first site: `ICvDealAI1::DoHumanOfferDealToThisAI`, `ICvGameDeals1::GetCurrentDeal`, `GetNumCurrentDeals`,
`ICvPreGame1::civilizationKeyAvailable`, `GetPersistSettings`, `multiplayerAIEnabled`, `ResetGameOptions`,
`SetMapOption`, `setPersistSettings`, `setPrivateGame`, `ICvPreGame2::pitBossTurnTime` (11, and 8 more below: 19); C methods with a site now,
never seen live, so B: `autorunTurnLimit`, `leaderKeyAvailable`, `overrideScenarioHandicap`, `setMultiplayerAIEnabled`,
`readActiveSlotCountFromSaveGame` (two sites), `ICvGameDeals1::GetProposedDeal`,
`ICvWorldBuilderMapLoader1::GetMapPlayers` (7); and `ICvPreGame1::quickMovement` (C to A, 9.2). Why W1 missed them
`[C]` for the deal functions (no Ghidra function there, as above) and `[I]` for the pre-game ones: they are reached only
through the registration's pointer, and many compute the vtable slot by adding a constant to the vtable pointer before
the load, a shape W1's typing does not read. The pass's limits: only Lua functions and their callees two calls deep,
only receivers the two helpers or the name match identify; a C method reached another way is not looked for `[I]`.

Every other miss is explained or listed in `disagreements.tsv` (kind `live_no_site`, 15 [34, 34, 38]):

- the 11 of W1's time-boxed hand review still without a site (`misses.tsv`, causes in
  `../02-exe-internals/dll-interface-call-sites.md` section 6; its three deal methods have their sites since the sweep);
- **4 methods W0 saw only in local runs and W2's own runs saw again on the product path at `main`** `[C]`:
  `setVictories`, `ICvCivilizationInfo1::IsLeaders`, `ICvGameContext1::GetNumLeaderHeadInfos`,
  `ICvMinorCivInfo1::GetArtStyleSuffix` (S2 setup screens and S2m). With the proxy at `main` the patch-caller list
  covers the proxy that ran, so they are A, mark `C`, without an EXE site found (the other 6 of this group of 10 have
  their sites since the sweep);
- (the 10 `ICvPreGame1` methods seen only in local runs (W0) and W2's harvest of them, never in a W2 run of its own,
  all have their EXE site since the sweep, and S8 counted all ten in W2's own runs, so they are A with mark `C`
  (mark `I` until 17:56, `L` until 18:35):
  `civilizationKeyAvailable` and `multiplayerAIEnabled` in the Lua functions `IsCivilizationKeyAvailable` and
  `GetMultiplayerAIEnabled`; the other eight in the configuration step below.)

**The configuration step `[C: bytes of the local 4390913 copy, 17:58-18:02]`.** No Lua function of the EXE calls
`quickstart`, `setAlias`, `setBandwidth`, `setEmailAddress`, `setGameUpdateTime`, `setQuickHandicap`, `setQuickstart`
or `SetCityScreenBlocked`, but the key names `Alias`, `Bandwidth`, `GameUpdateTime`, `QuickHandicap` and
`CityScreenBlocked` are strings of the image, each pushed in one EXE function, `0x0071f090`. It gets the game context
and the pre-game (the same helper as the Lua functions), resets the game, the players and the slots, then reads the
game's configuration keys one by one and sets the pre-game from them: `setQuickstart`, `setAutorun`,
`setAutorunTurnLimit`, `setBandwidth`, `setAlias`, `setEmailAddress`, `setLoadFileName`, `setGameUpdateTime`,
`setQuickHandicap`, `SetCityScreenBlocked`, then `loadFromIni` and `quickstart`, all on the pre-game. Its one caller is
the application's init function (the one that logs "Application Init" and the command line), behind a check whose
meaning is not read `[I]`. So these eight calls come once per launch, which is what the 55 local runs show (once per
run). W1 has no site anywhere in this function (its receiver is held in a register W1 does not type). S8's two runs
(18:30) counted all eight once each, in the front-end window, thread `ui` `[L]`, which fits the once-per-launch
reading; why W2's earlier 13 runs did not count them is not read (the check in the init path is the candidate) `[I]`.
The 8 sites are in `hand-sites.tsv`.

Checked 2026-12-02 05:31 (worker D): no commit on any branch reachable on `origin` adds or removes a line naming any of
the then 24 local-only methods in `proxy/src` (`git log --all -G` over the 24 names); outside `research/`, `tracker/` and
`docs/` the names occur only in committed counter files, in the server's direct feed code
(`server/src/remote/srv_remote_feed.cpp`: the server's own calls into the DLL, which no counter counts) and in two test
tools that call the DLL's Lua functions. So no proxy build of the repository called them itself `[C]`; a build from a
branch never pushed cannot be excluded `[I]`.

### 9.4 Disagreements (`disagreements.tsv`, 112 rows at 14:20; 116 offline)

| Kind | Rows | Resolution |
|---|---|---|
| `live_no_site` | 15 (34 at 16:2x, 38 offline: the route getters, the deal methods and 19 methods of the Lua sweep now have a hand site) | listed (9.3) |
| `patch_also_calls` | 47 (46 until the sweep gave `quickMovement` its EXE site) | resolved as A, mark `I`: the EXE has a site; the live count may include the patch's calls |
| `patch_only_live` | 3 (4 until 17:56) | resolved: not A. `ICvUnit1::CanSwapWithUnitHere`, `CanEmbarkOnto`, `CanDisembarkOnto` (the server renderer's move-path markers, `proxy_ui_bridge_rt.cpp`) are seen live, have no EXE site, and are called by the patch: C. (`ICvPreGame1::quickMovement`, the proxy's pacing glue, was the fourth until the sweep found its EXE site in the Lua function `GetQuickMovement`: A, mark `I`, row `patch_also_calls`.) |
| `weak_site` | 20 | listed: B on sites whose pushed bytes differ from the argument size (W1 section 5) |
| `headless_host_only` | 4 | resolved: four `ICvGameContext1` counts (`GetNumPlayableMinorCivs`, `GetNumTechInfos`, `GetNumUnitCombatClassInfos`, `GetNumUnitInfos`) were seen only under the 32-bit headless tool, which is not the EXE: C |
| `counter_blind` | 4 | listed: 9.5 |

### 9.5 What the counters cannot see (`counter-blind.tsv`, `tools/ifcat/reconcile/counter_blind.py`) [C, code read 2026-12-02]

Every EXE-to-DLL call reaches the proxy's wrapper (the server is another process, so the EXE has no other way into the
DLL). The generated wrapper forwards it to the server, which counts it in `proxy-calls.tsv`, unless a hand-written
hook answers it. The script reads the 74 EXE-to-DLL hooks in `proxy/src/*.cpp` (and the helpers they call, one level
deep; the table adds the two `ICvUnknown` rows): 65 cross or answer through a counted local path, 5 cross once and answer later calls from a cache (`GetPlotDirectionX/Y`, `GetCityPlotX/Y`,
`GetHexDebugLayerNames`: seen, undercounted), and the local answers that go through the epoch mirror or the canonical
handles record `NoteLocal` (the proxy's `local` rows). Not counted at all:

- `ICvPlot1::NextUnitNode`, both overloads (slot 50 C, slot 51 B): the proxy walks the snapshot its `HeadUnitNode`
  fetched, with no call, count or log. "Not seen live" therefore carries no weight for these two; slot 51 has the EXE
  site (the unit list walk after `HeadUnitNode`, which is A) `[I]`.
- `ICvCombatInfo1::TEMPGetRawCombatInfo` (C) and `ICvGameContext3::Debug_GetHeap` (B): answered locally and not
  counted, but the first call writes "answered ... locally" to `vpproxy.log`. In 6,082 local proxy logs read on
  2026-12-02 these lines occur only in offline harness runs (`hutest`, host not the EXE), never in a run with the EXE
  as host.
- `ICvUnknown::QueryInterface` and `Destroy` in part (a `QueryInterface` of the wrapper's own chain, a `Destroy` that is
  not the last; W0's reading, `interfaces-and-traffic.md` section 11): both are A, so no verdict depends on it.

### 9.6 The tripwire `[C for the script; the runs are 9.7]`

No test build: the product's own counters are the tripwire. `python -I tools/ifcat/reconcile/tripwire.py
[--repo-runs] [--list FILE] [--root DIR ...] [--out tripwire.tsv]` reads every run folder's `proxy-calls.tsv` and
`vpproxy-calls.tsv` with W0's readers (`tools/ifcat/stored/stored_counters.py`: same key matching, headless-host runs
skipped, a local run only with the EXE as host and a named build), and the `vpproxy.log` lines of 9.5. A run whose id
is in W0's `runs.tsv` is phase `stored` (the verdicts were made from it; silent by construction), any other is phase
`tripwire`. Exit 1 when a tripwire-phase run counted a verdict C or D method; the method then moves to A and is reported.
Since no C or D method is a counted local answer, the server's file alone covers them: a run killed before the proxy's
clean shutdown still counts.

Limits: `ICvPlot1::NextUnitNode(IDInfo*)` (slot 50) cannot be watched (9.5): its C rests on the static pass alone. The
patch-called C methods (9.4; four until 17:56, three since `quickMovement` is A) are reported in column `patch_explained` and never fail the check: the counters
cannot tell the patch's calls from the EXE's while the pacing glue or the path markers are on.

### 9.7 Tripwire runs

- 2026-12-02 05:33, preview: the repository runs and W0's local list plus `C:/c5-64bit-work/5300/w2` (W2's harvest
  folder at that time): 577 runs read, all phase `stored` (66 repository, 511 local: exactly W0's counted set; every
  harvested run was a byte-equal copy of a stored one), 0 tripwire-phase runs. No stored run counted a C method
  (consistency check); the four patch-called C methods appear as `patch_explained`. SILENT.
- 2026-12-02 14:29 (worker F; `tools/ifcat/evidence/5305/tripwire.tsv`): `tripwire.py --repo-runs --list <W0's local
  list of 7,187 counter files> --root` W2's eight run folders (`C:/c5-64bit-work/5300/w2/inst-c5h-55-c/logs-{s3a,s3b,
  s3c,s3d,s2m,s2a,s2b,s2c}`), watching the 167 C methods of the verdicts before the hand review. 585 runs read: 577
  phase `stored` (W0's set; W2's 506 harvested runs are byte-equal copies of them) and **8 phase `tripwire`**, W2's own
  runs: EXE build 26577625, proxy and server `37be55edc` (clean), DLL pin `d351d20b3` release, proxy mode on with
  local answers, `server.cfg` as the Goldberg copy `c5h-55-c` has it (`runs.tsv` of 5303); S3 net orders by Lua on a
  Large turn-200 save (s3a-s3d; s3a-s3c end in a server death, so only the proxy's file there), S2 setup screens and
  new games (s2a-s2c, s2m), S4 combat inside s2b. No C method counted; `patch_explained` only `ICvPreGame1::quickMovement`
  and the three `ICvUnit1` move-path checks. **SILENT** `[L]`. These 8 runs also fed the verdicts through W2's table,
  so their silence checks the two readers against each other rather than adding independent coverage.
- 2026-12-02 14:39 (worker F): the 823 counter files on C: newer than W0's local list (`find /c/c5-64bit-work /f
  -maxdepth 8 \( -name vpproxy-calls.tsv -o -name proxy-calls.tsv \) -newer <W0's local list>`), read alone: 73 runs,
  SILENT. **Corrected 16:5x:** read together with W0's list (next entry), 55 of 5087's 58 runs and 0042's 3 are
  byte-equal copies of runs W0 had already counted (copied later, so newer by date): not new coverage. The F: half of
  that search had not finished after almost 3 h (14:30-17:2x) and was stopped; a search limited to the 84 known F: run roots
  (the 73 of W0's list plus 13 top folders changed since) found nothing in 10 min and was stopped too (F: is the
  storage drive and was busy). **F: runs written since W0's list (the morning of 2026-12-02) are not read by the
  tripwire** `[C]`; W0's list covers F: up to then.
- 2026-12-02 17:16 (worker F; this is `tripwire.tsv`): ONE run over every source, watching the 162 C methods of the
  verdicts with W2's part 2: `tripwire.py --repo-runs --list <W0's list + the 823 + 388 further C: files newer than
  14:38> --root C:/c5-64bit-work/5300/w2/inst-c5h-55-c --root C:/c5-64bit-work/5300/w2b/inst-c5h-55-c` (about 60 min on
  a busy disk). 603 runs: 577 phase `stored` (W0's set, which holds the hotfix suite's runs up to the morning of
  2026-12-02, among them 5087's: silent by construction) and **26 phase `tripwire`**: W2's 13 own runs (they fed the
  verdicts too: a cross-check of the readers) and **13 runs no verdict was made from**, all EXE build 26577625 on DLL
  pin `d351d20b3` and proxy/server `37be55edc` unless named: 5087 3 (a release-suite `rel-tiny` and two live runs),
  5125 2 (multiplayer Force Resync, host on `bfe858cfd` and joiner), 5128 2, 5134 4 (second load in one session), and 2
  more of ticket 5140 (no ticket file in this branch). No C method counted; `patch_explained` `quickMovement` and
  the three `ICvUnit1` move-path checks. **SILENT** `[L]`. Reconciled with `--tripwire`: `tripwire_runs` 26,
  `tripwire_silent` `yes` for 161 C rows (empty for `NextUnitNode` slot 50, which no counter sees).
- 2026-12-02 18:32 (worker J; this is `tripwire.tsv`, final): the same sources passed as one list of counter files
  (`tripwire.py --repo-runs --list <the 8,398 files of the 17:16 run, W2's run folders included> + S8's 4 files`; no
  folder walk, 11 s with a warm cache, 7.5 min cold), watching the 154 C methods after the sweep. S8's two runs:
  `C:/c5-64bit-work/5300/w2b/inst-c5h-55-mpk/logs-s8-host/run/20261202-173405-7388-1` (host) and
  `.../inst-c5h-55-mpk2/logs-s8-join/run/20261202-174303-37132-1` (joiner): EXE build 26577625, hotfix 0.1b6h1 laid
  on both Goldberg copies, DLL pin `d351d20b3`, two-human INTERNET game, turns 0-3. 605 runs: 577 `stored`, **28
  `tripwire`** (W2's 15 own runs and the 13 independent ones of 17:16). No C method counted; `patch_explained` only
  the three `ICvUnit1` move-path checks (`quickMovement` is A since the sweep). **SILENT** `[L]`. Reconciled with
  `--tripwire`: `tripwire_runs` 28, `tripwire_silent` `yes` for 153 C rows (empty for `NextUnitNode` slot 50).
  F: runs written since W0's list are still not read (entry of 14:39).
- The C methods that W2's part 2 saw (9.2: `DoHumanDemand`, `GetHistoricDeal`, `GetNumHistoricDeals`) are what the
  tripwire exists to catch: C methods called live. They were caught as W2 coverage, not by this script, and moved to A.

### 9.8 Called by the original EXE, by the 64-bit server, both or neither (2026-12-02 06:26; product-only 12:36) [C unless marked]

Added on the MC's order (#27386): per EXE-to-DLL method, whether the 64-bit server's own code calls it on the DLL.
`python -I tools/ifcat/reconcile/server_uses.py --out tools/ifcat/evidence/5305/server-uses.tsv`, then
`reconcile.py`, which adds `server_uses`, `server_evidence`, `exe_server`, `server_mode` and `server_direct` to the
verdict table (schema section 3 W4). A static search of this repository's source, no build: `server/src` and
`render/src`, `render/include` (the renderer names no DLL interface); the DLL's own 64-bit changes are in the fork, not
here, and tests and tools are out of scope. A call counts when its receiver is a variable declared with an interface
type in the same file, or a `static_cast` to one, and the method is in that interface's chain (`[C]`, 256 methods), or
when the method's name is declared by exactly one interface of either direction (`[I]`); an overload whose argument
count does not decide it is listed under both slots, mark `[I]` (13). A call that only runs the EXE's own call of the
same method does not count: the server's hook for that method (`ServerHook_<Interface>_<method>`) and the two Lua
trampolines `UtilTramp` and `WbTramp` (`server/src/remote/srv_remote_lua.cpp`). Names declared by several interfaces
on an untyped receiver are not assigned (about 20 call sites, mostly not interface calls).

**"Used by the 64-bit server" means the product server** (lead-5300's decision of 2026-12-02 on #27392): `server.exe
--remote`, the path that ships, with the EXE through the proxy. `server_uses` is `yes` when `server_mode` is `product`
or `both`, and `exe_server` is derived from it and the verdict only. The server's direct mode (`server.exe` without
`--remote`: the stand-alone test host that boots the DLL, runs pregame, new game, turns, saves and loads with no EXE;
`srv_main.cpp`, `srv_ifaces.cpp`, `srv_save.cpp`, `srv_civ5save.cpp`, `srv_lua.cpp`) is the separate column
`server_direct`; `server_evidence` names the callers of either mode. (This replaces the counts of 06:26, which counted
both modes: exe 572, both 260, server 9, neither 158.)

| `exe_server` | Methods | Meaning |
|---|---|---|
| `exe` | 756 (748 at 16:2x, 745 at 14:20, 743 offline) | verdict A or B; the product server does not call it (171 of them only the direct mode calls) |
| `both` | 89 | verdict A or B, and the product server calls it (13 of them the direct mode too) |
| `server` | 2 | verdict C, the product server calls it: `ICvCombatInfo1::GetMaxDamageMemberCount` (the feed's combat reader, `OnCombat`) and `ICvPlot1::NextUnitNode` slot 50 (the server's `HeadUnitNode` hook walks the unit list for the proxy; the overload is not resolved, `[I]`) |
| `neither` | 152 (160 at 16:2x, 163 at 14:20, 165 offline: the hand reviews, W2 part 2 and the Lua sweep moved 13 C methods up) | verdict C and not called by the product server: the first list of what a new interface could drop (7 of them the direct mode calls: `ICvGameContext1::GetNumTechInfos`, `GetNumUnitInfos` and five `ICvPreGame1` setters with an unresolved overload) |

The product server calls 91 methods itself (the renderer's feed: plots, units, cities, players, combat; the proxy's
mirror and canonical handles; save variants; the database and Lua glue); the direct mode calls 191
(`server_direct` = `yes`), most of which the EXE calls too: they show what a host without the EXE needs to drive a game.

### 9.9 Not verified

- `server_uses` is a source search: a call through a receiver typed in another file, or through a name several
  interfaces share, is missed `[I]`; a call in a function that is never reached is counted. The direct-mode file list
  is by the files' own headers, not by a call graph.
- The 10 harvest-only `ICvPreGame1` methods of 9.3 are settled (sites since the sweep, counted in S8's own runs).
  16 A methods are still seen only in local or harvested runs (mark `L`, all with an EXE site); why W2's runs before
  S8 did not count the configuration step's eight is not read `[I]`.
- The 47 A methods W2's own runs have not seen (75 before S8, 146 at 14:20): their thread and rate come from
  harvested runs (`thread_how` `holder interface`, the holder's thread, not the call's) or are empty (14 seen only in
  W0's runs).
- The tripwire does not read F: runs written after W0's list (9.7), and it watches the C list only through the
  product's counters (9.5): `NextUnitNode` slot 50 rests on the static pass alone.
- S6's proxy totals may be partial: the run ended in a deadlock made by the test and was stopped under an override
  (W2, 2026-12-02); W2's `runs.tsv` has no proxy totals for it, so its sightings come from the server's totals:
  methods only the proxy answers locally were not counted there.
- The hand reviews and the Lua-registration sweep of 9.3 read the per-plot record function, the 766 Lua registrations
  (two calls deep, receivers identified by the pre-game helper, the game-holder helper or a name match) and the
  configuration step. Other functions that reach an interface through a register-held pointer or a vtable slot
  computed by an added constant, outside those, may hide further sites of the 154 C methods `[I]`; the sweep's slot
  readers are pattern scans checked by hand only where a site was taken. The 15 `live_no_site` A methods (9.3) were
  not looked at by the sweep beyond the name match (their names have no Lua function).
- The hook classifier of 9.5 reads source text one helper deep; a hook that counts through a deeper chain would show as
  blind (none did: every blind row was read by hand).
- That the EXE's own vtable of each interface is the SDK's (section 4): the verdicts are per slot of the pin's headers.

## 10. The owner's page: how it is built and checked (ticket 5306, W5) [C, 2026-12-02]

The catalogue and the verdicts are turned into ONE self-contained HTML page for a reader who knows the DLL source and
the EXE only from outside. The page is built by a script, never edited by hand: a revision is a change to data, prose or
script. Workers and leads never publish, send or upload it; the MC publishes it as a private artifact on its own word.

**Build** (from the repository root; no network; Python with `-I`):

    python -I tools/ifcat/artifact/build_page.py --record

- Inputs, read only: `tools/ifcat/catalogue/` (methods, topics, `order.json`), `proxy/model/exe-call-verdicts.tsv` and
  `tools/ifcat/evidence/5305/` (verdicts, recall, disagreements, counter-blind), `tools/ifcat/evidence/5301/runs.tsv`,
  `tools/ifcat/evidence/5302/` (call sites, GUIDs, pointer sources, outside-the-interface items, build 4390913),
  `tools/ifcat/evidence/5304/sdk-headers.tsv`, and the folder's own `prose.txt` (all section texts, `{placeholders}`
  filled from the data), `run-labels.tsv`, `dll-server.json` (section 6, curated), `page.css`, `page.js`, `boundary.svg`.
- Build 26577625's half of the address appendix is read at build time only from the local private folder
  `C:/c5-64bit-work/5300/private/` (`*/call-sites-26577625.tsv`, `*/caller-names.tsv`; same row order as 5302's
  `call-sites.tsv`, checked per row). Without that folder the page leaves that half out with a note. It is never
  committed, posted or written anywhere but the built page (D363).
- Output: `exe-dll-interface.html` in the owner's deliverables folder, found at run time as
  `%USERPROFILE%/Desktop/c5-64bit-patch-deliverables/`; `--out FILE` writes elsewhere (scratch only).
  `--record` writes `tools/ifcat/evidence/5306/build-summary.json` (counts, sections, sizes, input hashes; no paths,
  no addresses). `--verdicts`, `--w4` and `--provisional TEXT` build from an unmerged verdict table with a banner
  (used before 5305 merged).
- Sections (10): the answer (one filterable table of all 999 EXE-to-DLL methods: verdict, called by, mark, situation,
  thread, rate, call sites, note; counts per interface and verdict above it); how the boundary works (diagram of the
  three directions, the order of calls); per interface; what the DLL asks of its host; outside the interfaces; how the
  DLL and the server talk today (added scope: channels in use and possible additions); nuances and traps (host must /
  if it does not / found by); recommendations for a rework (section 9's hypotheses with status and verdict lines);
  method, confidence and not verified; "Addresses: private, not for publication" (the only section with addresses).
- "Called by" is W4's `exe_server` column (exe / server / both / neither), from the PRODUCT server only; the
  stand-alone test mode's calls (`server_direct`) appear only as a note in the method section.

**Check** (runs after every build; exit 1 on a problem): `python -I tools/ifcat/artifact/check_page.py FILE`.
It fails on ticket and decision numbers, project-internal names, people's names, handles and e-mails (the owner's
terms are read at run time from git config, the remote and the user profile, never written in the script), local
paths, anything from the other port's documents (D179), decompiler names and listings, line numbers, any address
outside `section id="addresses"`, a broken page contract (one title, colour tokens with a dark mode, only the allowed
font CDN) and a missing section title. Text cleaning lives in `tools/ifcat/artifact/textrules.py`: fix a leak there,
never in the page.

**Look** [L, 2026-12-02]: the page was rendered with Microsoft Edge headless (`msedge --headless=new
--screenshot=... --window-size=W,H`; headless windows have a minimum width, so the phone width was tested in a 390 px
iframe) in light and dark, at 1400 px and 390 px. At 390 px no element runs past the viewport with every details block
open. Pictures stay in scratch folders, never in git. Fixes from the look are in the builder and its assets.

**Built** [C]: 2026-12-02 19:05 EST, from main at `c68972736` (5305 merged: verdicts final of 18:35), with
`python -I tools/ifcat/artifact/build_page.py --record`: 1,485,466 bytes, ten sections, check PASS, no provisional
banner. Verdicts A 708 / B 137 / C 154 / D 0; headline recall 693 of 708 (97.9 %, the `verdict_a` row of
`recall.tsv`); called by EXE only 756 / server only 2 / both 89 / neither 152; tripwire line from
`tripwire.tsv` (605 runs, 28 of them tripwire-phase, none counted a C method); 4,073 appendix rows for build
4390913, the private half present (read from the private folder at build time). Summary:
`tools/ifcat/evidence/5306/build-summary.json`.

**Text rules worth knowing** [C]: the verdict table's notes and recall rows are written in the reconciliation's
shorthand (package names, run-set keys such as `repo+local+w2h`, `not_found`); `textrules.clean_note()` and
`RECALL_WORDS` in `build_page.py` turn them into words. A new note pattern or recall basis in a later verdict table
shows up on the page as raw shorthand until a rule is added there; the check does not catch shorthand that is not a
project name. The headline recall takes the `verdict_a` row when present, else `repo_local_no_patch_only`.

**Review fixes** [C, 2026-12-02 20:2x-20:5x EST, ticket 5147, from the Architect's review in research/07
`architect-2026-12-02-interface-catalogue-epic.md` section 14]: the 19:05 build above is superseded by a rebuild with
`python -I tools/ifcat/artifact/build_page.py --record` into the deliverables folder (1,520,222 bytes, check PASS,
same verdict counts; `build-summary.json` now also hashes `method-situations.tsv`). Fixed at the source:
- Net messages: the stale evidence line "7 of its 64 methods were seen; multiplayer is untested" (topic
  `net-loopback.json`) now gives the final figures: 50 of the 64 `ICvNetMessageHandler1-3` methods A, 14 B, with the
  targeted net-order runs and the two-human internet game.
- Loads: section 6's "Saves and loads in one transfer" (`dll-server.json`, from `proxy-design.md` 11.6) now says a load
  body without a size crosses by the pull session of `proxy-design.md` 15.2 item 3, a sized stream in one transfer
  (as `StreamInArg` in `proxy/src/proxy_rt.cpp` does); 11.6 carries a dated correction pointing to 15.2.
- Text rules: `textrules.strip_addresses` imports `check_page.NOT_ADDRESSES` (one list, not a copy), so 0x7FFFFFFF stays
  a size; "...; 0x... is one:" becomes "one of them (address in the appendix):" and "in the global 0x..." "in a global
  (address in the appendix)". Found on the way: the `vpproxy.log` note rule held two backspace characters where `\b`
  was meant and never matched (one raw log-file name reached the page); fixed.
- **Situation column**: for A it lists the situation classes in which W2's targeted runs saw the method
  (`tools/ifcat/evidence/5303/method-situations.tsv`, keyed by `model_key`), in a fixed order, **up to N = 4**; a method
  seen in more than 4 of the 13 classes reads "general (k of 13 situation classes)". Why 4: of the 708 A methods 648
  have rows there; per method the class count is 1: 109, 2: 39, 3: 79, 4: 44, 5: 38, 6: 143, 7: 70, 8-13: 126. The sets
  of 5 or more span both the front end (setup, new game) and the game (load, human turn, net, WorldBuilder), e.g. the
  80 methods seen in exactly {setup, new game, load, human turn, net, WorldBuilder}, so no class characterises them,
  and five or more names do not read in a cell. Result: 271 listed, 377 general, 60 with no row in the table (seen
  only in harvested or local runs, or 4 net-order runs the table does not carry) keep the verdict table's
  `live_situation_class` (one class). `ICvBuildInfo1::GetType` now reads "loading a game; combat; net messages,
  multiplayer". Constant `SITUATION_GENERAL_ABOVE` in `build_page.py`.
- Nice-to-haves done: the short answer says the 47 A methods the patch also calls all have an EXE call site; the six
  hypothesis evidence lines citing the proposal dropped; project notes cited by short keys N1-N21 (title on hover)
  with one list in the method section (replaced 2026-12-02 by plain topic labels, see the owner's revision below); section 4's identical blocks merged (engine utility 1-4, UI 1-2, file and log
  classes, script system and args) and its doubled heading retitled; section 9's disagreement table head "Kind |
  Count | Methods", a legend for cached / blind logged / blind / partly blind, the slot column (the two `NextUnitNode`
  rows are slots 50 and 51) and a table of the 15 seen-live-no-site methods with a reason each, the 4 unexplained
  (`IsLeaders`, `GetNumLeaderHeadInfos`, `GetArtStyleSuffix`, `setVictories`: seen only in runs the static pass was
  not checked against, not hand-reviewed) marked; one address format in the appendix (0x and eight upper-case hex
  digits, both builds); the answer notes "first 16 of N sites listed" now say all N are in the appendix (the verdict
  table keeps 16 addresses, the appendix every site: rows = N for all 26); a "Copy as TSV" button on every table
  (the rows shown, with titles; clipboard API, fallback to a selected text area); "EXE only" explained as A and B
  together; the private notice under the title as well.
- Left for the owner's revising session: none of the review's list; possible next steps are a click-through of the
  copy button inside the artifact viewer, and grouping the 60 fallback situations by run kind.

**Filters operated** [L, 2026-12-02 20:4x]: Edge headless (`msedge --headless=new --dump-dom` on a scratch copy of the
page with a test script appended; no picture) set the select boxes and the search box by script and read the rows
shown: all 999, verdict A 708, C 154, called by EXE only 756, A and EXE only 622, interface `ICvUnit1` 43, search
"GetType" 22, "general" 377, A with "net messages" 117, a nonsense search 0, the host table's "needs the EXE" 289 of
616, the appendix's `ICvGame1` 347 of 4,073: each equal to the count from the embedded data, and the page's own "n of
m rows" line agreed. The copy button is present; the clipboard itself was not exercised headless.

**Not verified**: the page inside the artifact viewer itself (the MC publishes it; the look above was a local file in
Edge); the copy button's clipboard write (headless; the viewer may refuse clipboard access, then the button says so);
the native-build caller names (`native_caller_names` false: no names file in the private folder at build time).
Correction 2026-12-02: the filters were operated by script (above); this line said before "not operated".

**Owner's revision** [C, 2026-12-02 21:xx EST]: The owner asked for four fixes. All of them are made in `tools/ifcat/artifact/`,
and `check_page.py` now fails on each one before the appendix:
- Internal file names: the patch's own files are described in words. `textrules._CODE_WORDS` covers
  `srv_remote_objects.cpp` ("the server's interface objects"), `srv_remote_lua.cpp`, `proxy_rt.cpp`,
  `gen_runtime.py`, `audit_engine_calls.py` and `sdk_compare.py`; any other file becomes "the patch's source code".
  `model.json` and `interfaces.json` both become "the interface model". `VP64HiddenEmbark.inl` becomes "the DLL's
  hidden-embark addition", and `tools/x64-dll/build.py` "the DLL's build script". Public DLL file names (`CvDllUnit.cpp`
  and so on) and the export names stay. The check flags `*.py|json|tsv|inl`, `srv_*` and `proxy_rt` before the appendix.
- Commit hashes: notes of the form "[cited at a2627c8ac]" are dropped. The pin `d351d20b3` stays in the introduction.
- Citations a reader cannot open: a statement now cites "project notes on <topic>" (`textrules._NOTES_TOPICS`, one
  entry per notes file, 21 files; a file missing from the table is named by its title up to the first colon) or
  "traces of the real EXE with a counting DLL". Neither form carries a section number. The N1-N21 keys and their
  list in section 9 are gone. The check flags "notes N", "counting DLL, section" and "project notes: ..., section".
- Line numbers that `clean()` missed: "CvGameCoreStructs.cpp 524-527", "35-38 Destroy", "315-324 plot",
  "CvTeam.cpp/8475/2956", "(engine, 2081/2146/2177)", "at 14043-14051", and "(isEmbarked) 1314-1317 (GetID) 1848-1851
  (getOwner)", which now reads "(isEmbarked, GetID, getOwner)". New `_LINE_RULES` remove them. The check now also
  flags a line range up to 160 characters after a `.cpp`/`.h` name. Generic ranges ("25-100 ms", "92,000-113,000") pass.
- Look in a browser [L, 2026-12-02]: the built-in browser pane showed a scratch copy served by `python -m http.server`.
  The viewer's own wrapper was added by script: `body{margin:0}`, plus the viewport meta for the phone width. Checked
  in light and dark at 1100 and 1280 px, at the pane's own width (1024) and at 375 px, with no console errors. Two
  faults were found and fixed:
  (1) the per-interface bar chart's counts column (7.5rem) was narrower than "205: 155 / 26 / 24 / 0", which spilled
  past the page edge and made the page scroll sideways by 14-22 px; the column is now 10.5rem in `page.css`;
  (2) the diagram's "3 UI Lua" label sat on the dashed process border; it is now centred in the gap between the
  processes, with a surface-coloured halo (`.halo` in `page.css`, `boundary.svg`).
  The claude.ai viewer itself asks for a sign-in in the built-in browser, so the page was not opened inside it.
- Published as versions 2 and 3 of the same private artifact. The final build is 1,490,704 bytes, check PASS, with the
  same verdict counts.

**Editions and the Markdown export** [C, 2026-12-02 22:30 EST]. The owner approved the page and asked for two more things:
a Markdown version that agents can read, and a private and a public edition of both formats. One run of
`python -I tools/ifcat/artifact/build_page.py` now writes four files to the deliverables folder, and `check_page.py`
runs on each:

| File | Edition | Size | What it holds |
|---|---|---|---|
| `exe-dll-interface.html` | private | 1,490,843 | the page, with section 10 (every address, both builds) |
| `exe-dll-interface.md` | private | 1,237,402 | the same as Markdown, section 10 included |
| `exe-dll-interface-public.html` | public | 840,594 | sections 1-9: no appendix, no address, title "Public EXE-DLL Interface Catalogue" |
| `exe-dll-interface-public.md` | public | 595,451 | the same as Markdown |

- **Public edition** (`build(args, public=True)`): it never reads the private folder. It leaves out section 10 and
  its TOC entry, and it says "Public edition: the EXE addresses are left out" under the title and in the footer.
  `publicize()` rewords the body text that points into the appendix: "(address in the appendix)" becomes "(address
  left out of this edition)" (3 places in topics), and "all N call sites are in the appendix" becomes "N call sites"
  (verdict notes). What counts as sensitive, as decided here: the addresses of both builds, the build 26577625 half,
  the appendix's tables (call sites, GUID references, pointer sources, outside-the-interface sites) and any native
  caller names (none in this build). The verdicts, counts, signatures, GUIDs in section 3 and the prose stay. The
  marks legend still says "C confirmed by source, decompile or a counter file".
- **Markdown** (`tools/ifcat/artifact/build_md.py`, standard library): it is made from the built HTML, so both
  formats carry the same text after the same text rules and the same public/private split.
  - YAML front matter (`md_meta()` in `build_page.py`): edition, DLL commit, EXE builds, verdict counts and their
    meaning, called-by counts, recall, host answers, marks, section titles.
  - A "How to read this file" block.
  - Sections as `## N. Title`. Every table as a pipe table with all its rows, including the filterable ones the page
    builds from embedded JSON (999 answer rows, 616 host rows, 4,073 appendix rows in the private file).
  - Every evidence statement as one list item ending in `[MARK DATE | sources]`.
  - The diagram as its title and description.
  - `build_md.render()` reads only the `d-*` JSON blocks, because `page.js`'s own comment quotes the tag.
- **Checks added**:
  - `check_page.check(..., public=None)` takes the edition from the file name (`-public`) or `--public`.
  - The public edition fails on the appendix, on any address anywhere, on the words "appendix", "not for
    publication" and "Private copy", and on any build 26577625 value from the private folder. A negative test that
    checks the private files as public fails with 31,371 problems.
  - Markdown files are checked for front matter with the matching edition and for `## N. Title` headings in order.
  - Page-contract checks (CSS, title) run on HTML only.
- **Looked at** [L]: the public HTML in the built-in browser: 9 sections, 9 TOC entries, both tables built (999,
  616), no sideways scroll, no console errors.
- **Published**: the private page as version 4 of its artifact. The public page is a new private artifact (the owner shares
  it from its Share menu). The Markdown files stay in the deliverables folder only.
- Lost time: the Bash tool turned `\\b`, `\\n` and `\\1` inside heredocs into control characters and line breaks
  three times. Write code edits with the Write/Edit tools or a script file, never a heredoc.
