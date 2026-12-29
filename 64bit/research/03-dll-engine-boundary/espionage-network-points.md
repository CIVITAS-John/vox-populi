# Espionage network points: how they accrue, and fork #121 (ticket 5903, 2026-12-21)

impl-5903 (account B, workstation). Question of fork #121 (VP 5.5.1 + EUI, a Deity Assyria save, "spies gathering
intelligence stay at 0 network points after several turns"): is it VP64 or base VP?

**Verdict [L]: neither. Nothing in the reporter's save is stuck, on VP64's x64 DLL or on stock VP 5.5.1's 32-bit DLL.**
Over 12 turns (163 to 175) every spy gathering intelligence that read 0 network points (NP) was on its first turn in
a new city, and it had points on the next turn. That is the same on both DLLs. The two DLLs give the same espionage
code path [C]: VP64's pin `cd49e5a20` differs from `Release-5.5.1` in `CvEspionageClasses.cpp` only by the `(uint)`
casts on the save's vector sizes. Not a VP64 bug, and no upstream report is warranted. The reply asks the reporter to name
the spy and city if one really stays at 0 for several turns.

**Part 2 (ticket 5904, section 5):** on a plain CP + VP + EUI copy the overview shows 402 and 308 on 0.1b9h3 as on stock
[L]. The reporter's game ran the Community Patch's overview, which has no network-point text [C]; they closed #121 as
fixed, caused by "the new VP installer". So the 0 came from their install, not from our code [I].

## 1. How network points accrue (VP, `MOD_BALANCE_VP`) [C]

Source: `CvEspionageClasses.cpp` at `cd49e5a20` (the same logic at `Release-5.5.1`). Values: the `Defines` of the
Release-5.5.1 test database (`F:/c5-64bit-work/5381/testdata551/db/Civ5DebugDatabase.db`, read from a copy).

- **When.** In `CvPlayerEspionage::ProcessSpy`, state `SPY_STATE_GATHERING_INTEL`: `iRate = CalcPerTurn(...)`.
  `CvCityEspionage::AddNetworkPoints` runs **only if `iRate > 0`**. It sets the rate and adds it to the stored amount
  (`Process` = `ChangeAmount(rate)`, then `MaxAmount = max(MaxAmount, Amount)`). A rate of 0 adds nothing. The stored
  value stays where it is and does not reset.
- **Rate** (`CalcNetworkPointsPerTurn`, gathering intel or schmoozing; computed in this order):
  1. Base `ESPIONAGE_NP_BASE` 50.
  2. Plus spy rank × `ESPIONAGE_NP_PER_SPY_RANK` (0).
  3. Plus 15 × (cultural influence level − 1) on the city owner, with `ESPIONAGE_NP_CULTURAL_INFLUENCE` 15.
  4. Plus tech difference × `ESPIONAGE_NP_PER_TECHNOLOGY_BEHIND` (0).
  5. Plus player modifiers and religion.
  6. Gathering only: minus the counterspy's `CounterspyNPRateReduction` × (counterspy rank + 1). For
     `ESPIONAGE_EVENT_CHOICE_COUNTERSPY_NETWORK` that is 20 per level.
  7. The policy (`POLICYMOD_STEAL_TECH_FASTER_MODIFIER`) and trait percent modifiers.
  8. `max(0, ...)`.
  9. Gathering only: × (100 − security × `ESPIONAGE_NP_REDUCTION_PER_SECURITY_POINT` 100 / 100) %.
- **City security** (`CvCity::CalculateCitySecurity`, clamped to 0..`ESPIONAGE_MAX_NUM_SECURITY_POINTS` 100):
  - Base 20.
  - Plus the handicap's `SpySecurityModifier`: Settler 20, Chieftain 10, all others 0, Deity included.
  - Plus buildings, for example Constable 15 (+90/360 per pop), Police Station 10 (+180/360 per pop), Great Firewall 50,
    Jail 20.
  - Plus player-level modifiers, for example the Rationalism finisher 12.
  - Plus a double-cross counterspy, −30.
  - Population −2 each.
  - Trade routes −5 each.
  - Excess unhappiness −4 each.

  At security 100 the rate is +0 for as long as the city stays at 100.
- **Resets.** When a spy arrives in a city its amount is set to 0 (`AddNetworkPoints(..., 0, bInit)`). Moving it away
  calls `ResetProgress`. A mission spends its scaled cost from the amount (`iNewNPValue = GetAmount − cost`). Passive
  bonuses are judged by `MaxAmount`.
- **What the player sees** (`(2) Vox Populi/Core Files/Overrides/EspionageOverview.lua`, used with EUI too, when VP's
  copy wins over the Community Patch's file of the same name; section 5, 2026-12-21: in fork #121 the CP copy ran):
  - Gathering intel or schmoozing: `TXT_KEY_NETWORK_POINTS` = "{stored} NP (+{per turn})", from
    `Player:GetEspionageSpies()` `NetworkPointsStored` / `NetworkPointsPerTurn`.
  - Travelling (turns left ≥ 0), or with a mission focus set: other text.
  - Otherwise nothing.

  So a spy reads "0 NP (+r)" on its first turn in a city, and "x NP (+0)" in a city at 100 security or under a strong
  network counterspy.

## 2. The live A/B on the reporter's save [L]

Inputs:
- The save "Deity - Assyria.Civ5Save" (turn 163, Huge Continental Drift, Standard speed, CP v152 + VP v17, 22 majors).
  It was copied as `R5903-Deity-Assyria.Civ5Save` (sha256 `2a55e52d...`).
- The reporter's run folder `20261220-084559-14892-1`:
  - VP64 0.1b9h1, proxy repo `8bc96ff34`, DLL pin `cd49e5a20`.
  - x64 DLL `3a027f87...`, the same file as 0.1b9h3's.
  - 32-bit DLL `68737006...`, stock VP 5.5.1.
  - EXE 26577625. The run loaded turn 158 and reached 162.

Both arms are headless AI autoplay (the reporter's Assyria plays as AI too) from turn 163 to 175. Each runs the
read-only probe `server/evidence/5903/probe_5903.lua`, which reads every spy at load and at the start of player 0's turn.

| Arm | Program | DLL | Result |
|---|---|---|---|
| x64 (`x64-b`) | `server/run_server.py --load` with 0.1b9h3's `VP64Server.exe` (`ea3a0795...`) | 0.1b9h3 x64 `3a027f87...` | exit 0, 42.6 s, 13 censuses |
| x86 (`x86-b`) | civ5-headless `c5h run --load` | stock VP 5.5.1 `68737006...` | exit 0, 147 s (12.3 s a turn, peak 405 MB), 13 censuses |

- **At load (both arms, identical lines):** 19 spies, 15 of them gathering intelligence, none at ≤ 0 NP.
  - Assyria's spy 1 in Edinburgh: 402 NP, +32 per turn, security 36.
  - Assyria's spy 2 in Seoul: 308 NP, +41 per turn, security 17.
  - Assyria's spy 0 (a diplomat) in Santiago: 845 NP, +65 per turn.

  The figures check against section 1: 50 × 0.64 = 32, and 50 × 0.83 = 41.
- **The reporter's own game agrees.** Their `espionagelog.csv` at turn 160 had the same two spies at 253 NP (Edinburgh) and
  136 NP (Seoul), with no mission set. By the save, at turn 163, they had 402 and 308. So their spies were gaining points
  under VP64.
- **Over 12 turns:** `server/evidence/5903/stuck_5903.py` found 10 readings of 0 NP in each arm. Every one was a spy's
  first turn in its city, and the longest run of 0 in one city was 1 turn in both arms. No rate of +0 was seen, though
  the per-turn values ranged from 22 to 80.
- The arms' probe lines are byte-identical through turn 165 (68 lines). From turn 166 they differ: AI choices diverge
  between the two DLL sources (`Release-5.5-170` + the VP64 layers against `Release-5.5.1`). That is expected and not an
  espionage difference.

What was not covered:
- The reporter's own clicks: the human's spies under human orders, and the interface. Headless play is autoplay.
- Turns before 158: we have no save from then.

The overview's numbers cross the proxy as a plain `Player.GetEspionageSpies` Lua call:
- 30,301 calls in the reporter's run.
- There is no special treatment in `proxy/` (only the generated model entry).
- They are integers.
- Most of them probably come from EUI's city banners, which call it once per banner update [I] (ticket 5904).

## 3. A finding on the side: the stock 5.5.1 DLL stops on `City:HasCounterSpy()` for a city-state's city [L][C]

The first x86 probe run stopped 5 s after load with `0xC000001D`, during the load census.
- `crashlogs/CvAssert.log`: "Precondition failed in CvEspionageClasses.cpp:7290, ePlayer >= 0 && ePlayer < MAX_MAJOR_CIVS"
  in `CvCityEspionage::GetSpyAssignment`.
- The trigger was the probe calling `City:HasCounterSpy()` on Malacca, a city-state's city (owner 45), which an Austrian
  spy was travelling to.

At `Release-5.5.1`, `CvLuaCity::lHasCounterSpy` calls `GetSpyAssignment(owner)` with no major-civ check. VP64's pin
carries the guard, from fork commit `79e4e8100` ("Lua: refuse a non-major player index...", also for `HasSpy` and
`GetCounterSpy`), so the x64 arm was not affected. VP 5.5.1's own Lua never calls `HasCounterSpy` (grep of the kept
5.5.1 MODS tree), so only a mod's script reaches it on stock. The probe now skips cities of non-major owners.

## 4. Commands

`server/evidence/5903/run_5903.sh` (header: steps `check prep x64 x86 cmp`; `SUF5903` gives a new pair of run folders; the
x86 arm needs `--mods-dir` with the save's two mods, because c5h refuses `--no-mods` for a save that lists mods). Run it inside a GAP:
`START5903=<id> OVR5903=<id> FLOOR5903_MB=<MB> SUF5903=-b bash server/evidence/5903/run_5903.sh check x86 x64 cmp`. Then run
`python -I server/evidence/5903/stuck_5903.py <W>/x64-b.p5903.txt <W>/x86-b.p5903.txt`. Work folder `C:/c5-64bit-work/5903`
(218 MB).

## 5. Fork #121 part 2: the overview shows 0 while the DLL holds points (ticket 5904, 2026-12-21)

impl-5904 (account B, workstation). After section 2 the reporter's screenshot showed both spies at 0 (not opened here,
D431; the MC's description).

**Verdict: 0.1b9h3's overview shows the right numbers, the same as stock [L]; the 0 came from the reporter's install, not
from our code [I].** The reporter's game ran the Community Patch's (CP's) `EspionageOverview.lua`, or a copy of it, where
Vox Populi's (VP's) belongs [C, their call counts]. CP's file has no network-point text. The reporter closed fork #121
at 12:50 EST: "Issue has been fixed and it was related to the new VP installer." Which installer, and what they changed,
is asked on the issue (MC, 13:14 EST) and not answered at 16:45.

### 5.1 The live A/B on a plain CP + VP + EUI copy [L]

Copy `c5h-551-a` (mods form, VP 5.5.1, EUI with (3a), EXE 26577625), hidden; the reporter's save (sha256 `2a55e52d...`)
at turn 163. SLOT #54179-#54184, 10:31-10:39 EST. Arm s: the copy's 32-bit `vp551-ia` DLL `5b131612...` (stock VP 5.5.1
plus test instruments). Arm v: 0.1b9h3 installed (installer `cadfd684...`). Every reading below is equal on both arms:

| Reading | Edinburgh | Seoul | Santiago (diplomat) |
|---|---|---|---|
| `Player:GetEspionageSpies()` in the EXE's InGame state (on arm v through the proxy): stored, per turn, max | 402, 32, 402 | 308, 41, 308 | 845, 65, 845 |
| `TXT_KEY_NETWORK_POINTS` formatted there | 402 NP (+32) | 308 NP (+41) | 845 NP (+65) |
| The overview row's own text (`AgentProgress:GetText()`), and the screenshot | 402 NP (+32) | 308 NP (+41) | 845 NP (+65) |

The EspionageOverview state held VP's file on both arms (`GetNetworkPointsScaled` defined). So the proxy's table codec,
the model entry, EUI and the text key all keep the number.

Limits: the screen was opened with the popup event its buttons send, not by a mouse click. The server's own Lua state was
not read in the live game (the harness channel runs in the EXE); its values are section 2's headless reading of the same
save with the same x64 DLL file, 402 and 308. The reporter's 0.1b9h1 was not run: between the two releases' cuts
(`8bc96ff34`, `dfb8fbb4d`) `proxy/src` and `ipc` are unchanged, `server/src/remote` changed only for 5787 (lock) and 5762
(bridges), and the x64 DLL is the same file [C, git diff].

### 5.2 Which overview ran in the reporter's game [C]

CP and VP each ship an `EspionageOverview.lua`. `server/evidence/5904/which_overview.py` counts, in a run's
`proxy-lua-calls.tsv`, the methods only one of them calls. In the Lua of `cd49e5a20` and of `Release-5.5.1` (CP, VP, (3a),
`UI_bc1`) no other file calls the methods of this table:

| Only caller | Method | Reporter (0.1b9h1) | Arm v (VP's file) |
|---|---|---|---|
| CP's file | `City.GetBuildingEspionageModifier` | 28,413 | 0 |
| CP's file | `Player.GetPolicyEspionageModifier` | 1,089 | 0 |
| CP's file | `Player.GetInfluenceSpyRankTooltip` | 50 | 0 |
| CP's file | `Player.HasSpyEstablishedSurveillance`, `IsSpySchmoozing` | 24 each | 0 |
| VP's file | `Player.GetCitySecurityTooltip` (each listed own city) | 0 | 22 |

The other VP-only methods (`GetSpyIdentificationChance`, `GetSpyKillChance`, `IsCityEventChoiceValidEspionage`) read 0 on
arm v too, so their 0 says nothing. The counts cannot tell CP's own file from a mod's copy of it.

What CP's file shows for a VP spy gathering intel [C, both sources]: the DLL returns `TurnsLeft` -1 and `PercentComplete`
-1 for that state, so the row's text is empty and its bar is clamped to 0 %. That this is the "0" of the screenshot is [I].

### 5.3 Why CP's file ran there [I]

- **The install:** the reporter names the new VP installer as the cause. A missing VP file, or files of two installs mixed,
  would leave CP's file as the one the game finds. The mechanism was not seen.
- **Other mods:** their `server.log` lists Trade Scanner (v 55), Quest Log (v 2.9) and Counterfactualizer (v 8.15) as
  active beside CP, VP and (3a), though the report said no other mods. No public file list was found; less likely since
  the close.

The game picks one file per name in the EXE. We know of no part of VP64 in that choice, and 0.1b9h3's table of replaced VP
files (`tools/installer/vp_lua_fixes.tsv`) has no `EspionageOverview.lua` [C]. No fix in VP64. For the launcher work
(epic 5665) the reporter's answer matters. Commands: runbook 3.5q.
