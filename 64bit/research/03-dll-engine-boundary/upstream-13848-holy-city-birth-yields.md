# Upstream #13848: no science and no City of God yield when the capital (holy city) grows (ticket 5551)

Ticket 5551, 2026-12-12, account B. Static analysis only: no game run. Sources: the text of upstream issue
VoxPopuliTeam/Vox-Populi#13848 (opened 2026-12-12 22:50 UTC by Trumtram; VP 5.5.1 + EUI + VP64's newest beta), read with
`gh issue view`. The reporter's screenshots, `autosaves.zip` and `Logs.zip` were NOT downloaded. This is an upstream
report, so the owner decides whether they are fetched (D308/D323). The DLL source is the beta 9 x64 pin `623567bc1`
(`deps/dll.lock`), the beta 8 pin `22a12e2bc` (what 0.1b8h1 ships) and upstream's tag `Release-5.5.1`, all read in a
`--shared` scratch clone of the fork (`C:/c5-64bit-work/5551/fork`, plus a `fetch` of VP64 `x64-0.1b9-pins`).
Evidence: `server/evidence/5551/`.

## 1. Result

- **Not a VP64 difference [C].** No VP64 commit touches the growth-yield path. `git diff Release-5.5.1 623567bc1 --
  CvGameCoreDLL_Expansion2/` has no hunk in `CvCity::setPopulation`. It also has none in `CvPlayer::doInstantYield`'s
  `INSTANT_YIELD_TYPE_BIRTH` and `INSTANT_YIELD_TYPE_BIRTH_HOLY_CITY` cases, in `CvReligionBeliefs::GetYieldPerBirth` /
  `GetYieldPerHolyCityBirth` / `IsBeliefValid`, or in the highest-population bookkeeping (a grep of the diff for `highest`,
  `birth`, `HolyCity`, `setPopulation`, `GetStateReligion`, `GetOwnedReligion` finds nothing on this path).
  `22a12e2bc..623567bc1` changes only the trade path cache and the A* open list. The one VP64 change near religion, in
  `CvReligion::CvReligion`, sets the holy-city coordinates to -1 when there is no holy city (pantheons, bug 0508 /
  upstream #13804). A founded religion still sets them from its holy city, so it does not apply here. Whatever the
  reporter saw, upstream's 32-bit DLL at 5.5.1 does the same.
- **The likely cause is upstream's rule, not a bug [C] for the rule, [I] for this game.** Every "citizen born" yield
  (Progress's +8 Science per birth, buildings' YieldFromBirth, beliefs' YieldPerBirth, and City of God's
  YieldPerHolyCityBirth) fires only from one block of `CvCity::setPopulation` (pin `CvCity.cpp` lines 16640-16658).
  That block runs only when the new population is above the city's highest population so far (`getPopulation() >
  getHighestPopulation()`), when the city is not in resistance, and when the city was not founded this turn. A city that
  regrows a citizen it lost before gets nothing from any of these sources. VP turns on
  `BALANCE_SETTLERS_CONSUME_POPULATION` (`CustomModOptionChanges.sql` line 54, `CvCity.cpp` line 30231): a Settler costs
  its city 1 citizen. A capital that built a settler, or starved, or lost a citizen to an event, regrows without any
  birth yield until it passes its old size. The report has both bonuses missing in that one city while every other
  city gets Progress's science. Two separate triggers failing together in one city fits this gate. No per-belief fault
  would do that. Not confirmed on the reporter's save, which was not fetched; the save's city `getHighestPopulation()`
  against `getPopulation()` on turn 112 would confirm or refute it.
- **"Revelation" plays no part in growth [C].** Revelation is `BELIEF_TITHE` renamed (`BeliefTextChanges.sql` 238). Its
  yields are Culture, Faith and Golden Age points per technology researched (`Belief_YieldFromTechUnlock`,
  `FounderChanges.sql` 85-97). City of God is `Belief_YieldPerHolyCityBirth` 15 Science, Culture and Faith times the
  cities following the religion, at most 25 (`FounderChanges.sql` 121-129).
- **No in-game text states the gate [C].** City of God's text says "When a Citizen is born in your Holy City". The
  Progress opener and the building texts say the same. A grep of the CP and VP text folders for "highest population",
  "previous high" and "population record" finds nothing. This is a text and clarity matter for upstream to decide.

## 2. The code path at the pin [C]

1. `CvCity::setPopulation`: when `getPopulation() > getHighestPopulation()`, the city sets the new highest. Then, if
   `!IsResistance()` and the game turn minus the turn founded is above 0, it calls `doInstantYield(BIRTH, bCityFaith
   true, ..., bEraScale false)` and `(..., bEraScale true)`. If the city has a majority religion and is the holy city of
   the owner's own religion (or has a pantheon majority and is the capital), it also calls `doInstantYield(
   BIRTH_HOLY_CITY, bCityFaith false, ...)`.
2. `CvPlayer::doInstantYield` (pin `CvPlayer.cpp` 26493-26538): BIRTH with era scale adds the city's era-scaled
   building yield, the player's `getYieldFromBirth` (Progress) and the beliefs' `GetYieldPerBirth`, times the era under
   `MOD_BALANCE_NEW_GREAT_PERSON_ATTRIBUTES`, plus the growth-percent yields. BIRTH without era scale adds the city's
   `GetYieldFromBirth`. BIRTH_HOLY_CITY reads the state religion's `GetYieldPerHolyCityBirth(eYield, player, city, true,
   followerCities)`.
3. `CvReligionBeliefs::IsBeliefValid` (pin `CvBeliefClasses.cpp` 2135): a founder belief needs the holy city's plot to
   be owned by the player and, with `bHolyCityOnly`, the city to be the holy city. A capital that is the holy city
   passes.

So in one city both Progress's science and City of God fail only when step 1's gate fails (or the city has no
majority religion, which would not remove Progress's science).

## 3. What was not done

- No headless run. The question the ticket asks (does VP64 differ from upstream) is settled by the source [C], since
  the two DLLs run the same lines here. A live run on a new game could show the gate [L]. It could not show what happened
  in the reporter's game without their save. If the owner fetches the save: load a copy headless on the pin, then read
  `Players[<the human player>]:GetCapitalCity():GetHighestPopulation()` and `:GetPopulation()` on turn 112. The explanation holds only if
  the highest is above the population. If the two are equal (the highest cannot be lower), it is wrong and the case is
  reopened.
- A reply draft for the owner is in ticket 5551 (no internal ids, D95). Nothing was posted.
